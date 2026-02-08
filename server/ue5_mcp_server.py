"""MCP server that bridges Claude Code to UE5's BlueprintMCP plugin."""

import asyncio
import json
import sys
from contextlib import asynccontextmanager
from typing import Any

from mcp.server.fastmcp import FastMCP

from ue5_connection import UE5Connection

# Global connection instance
ue5 = UE5Connection()


@asynccontextmanager
async def lifespan(server: FastMCP):
    """Connect to UE5 on startup, disconnect on shutdown."""
    try:
        await ue5.connect()
        print("Connected to UE5 BlueprintMCP plugin", file=sys.stderr)
    except Exception as e:
        print(f"Warning: Could not connect to UE5 on startup: {e}", file=sys.stderr)
        print("Will retry on first tool call.", file=sys.stderr)
    yield
    await ue5.disconnect()


mcp = FastMCP("ue5-blueprint", lifespan=lifespan)


async def _call(method: str, params: dict[str, Any] | None = None) -> str:
    """Send a command to UE5 and return the JSON result as a string."""
    try:
        result = await ue5.send_command(method, params)
        return json.dumps(result, indent=2)
    except ConnectionError:
        # Try reconnecting once
        try:
            await ue5.connect()
            result = await ue5.send_command(method, params)
            return json.dumps(result, indent=2)
        except Exception as e:
            return json.dumps({"error": f"Connection failed: {e}"})
    except Exception as e:
        return json.dumps({"error": str(e)})


# ============================================================
# Asset Commands
# ============================================================

@mcp.tool()
async def create_blueprint(path: str, name: str, parent_class: str = "Actor") -> str:
    """Create a new Blueprint asset in UE5.

    Args:
        path: Content path (e.g. "/Game/Blueprints")
        name: Asset name (e.g. "BP_MyActor")
        parent_class: Parent class name (default: "Actor"). Can be "Character", "Pawn", "GameModeBase", etc.
    """
    return await _call("create_blueprint", {"path": path, "name": name, "parent_class": parent_class})


@mcp.tool()
async def create_widget_blueprint(path: str, name: str) -> str:
    """Create a new Widget Blueprint (UMG UI) asset in UE5.

    Args:
        path: Content path (e.g. "/Game/UI")
        name: Asset name (e.g. "WBP_MainMenu")
    """
    return await _call("create_widget_blueprint", {"path": path, "name": name})


@mcp.tool()
async def duplicate_asset(source_path: str, dest_path: str, dest_name: str) -> str:
    """Duplicate an existing asset.

    Args:
        source_path: Full asset path to duplicate (e.g. "/Game/UI/WBP_Settings")
        dest_path: Destination directory (e.g. "/Game/UI")
        dest_name: New asset name (e.g. "WBP_Settings_Copy")
    """
    return await _call("duplicate_asset", {"source_path": source_path, "dest_path": dest_path, "dest_name": dest_name})


@mcp.tool()
async def delete_asset(asset_path: str) -> str:
    """Delete an asset from the project.

    Args:
        asset_path: Full asset path to delete (e.g. "/Game/UI/WBP_Old")
    """
    return await _call("delete_asset", {"asset_path": asset_path})


# ============================================================
# Blueprint Graph Commands
# ============================================================

@mcp.tool()
async def add_blueprint_node(
    blueprint_path: str,
    node_type: str,
    graph_name: str = "EventGraph",
    position_x: int = 0,
    position_y: int = 0,
    # CallFunction params
    target_class: str = "",
    function_name: str = "",
    # Event params
    event_name: str = "",
    # InputAction params
    action_path: str = "",
    # Variable params
    variable_name: str = "",
    # Cast params (also used by CallFunction target)
    # CreateWidget params
    widget_class_path: str = "",
) -> str:
    """Add a node to a Blueprint's event graph. Returns the node_id (GUID) and list of pins.

    Args:
        blueprint_path: Asset path of the Blueprint (e.g. "/Game/BP/BP_MyActor")
        node_type: Type of node to create. Options:
            - "CallFunction": Call a function. Requires target_class + function_name.
            - "Event": Override event (e.g. "ReceiveBeginPlay", "ReceiveTick"). Requires event_name.
            - "CustomEvent": Create a named custom event. Requires event_name.
            - "InputAction" / "EnhancedInputAction": Enhanced input event. Requires action_path.
            - "Branch": If/else branch node.
            - "VariableGet": Get a Blueprint variable. Requires variable_name.
            - "VariableSet": Set a Blueprint variable. Requires variable_name.
            - "Cast": Dynamic cast node. Requires target_class.
            - "CreateWidget": Create Widget node. Requires widget_class_path.
            - "Select": Select node (switch on value).
            - "SpawnActor": Spawn Actor from Class node.
        graph_name: Name of the graph (default: "EventGraph")
        position_x: X position in the graph
        position_y: Y position in the graph
        target_class: For CallFunction/Cast - the class name or path
        function_name: For CallFunction - the function name to call
        event_name: For Event/CustomEvent - the event name
        action_path: For InputAction - asset path of the InputAction
        variable_name: For VariableGet/VariableSet - name of the variable
        widget_class_path: For CreateWidget - asset path of the widget class
    """
    params = {
        "blueprint_path": blueprint_path,
        "node_type": node_type,
        "graph_name": graph_name,
        "position_x": position_x,
        "position_y": position_y,
        "target_class": target_class,
        "function_name": function_name,
        "event_name": event_name,
        "action_path": action_path,
        "variable_name": variable_name,
        "widget_class_path": widget_class_path,
    }
    return await _call("add_blueprint_node", params)


@mcp.tool()
async def connect_pins(
    blueprint_path: str,
    source_node_id: str,
    source_pin_name: str,
    target_node_id: str,
    target_pin_name: str,
) -> str:
    """Connect two pins between Blueprint nodes. Use node_ids returned by add_blueprint_node.

    Args:
        blueprint_path: Asset path of the Blueprint
        source_node_id: GUID of the source node (output side)
        source_pin_name: Name of the output pin on the source node
        target_node_id: GUID of the target node (input side)
        target_pin_name: Name of the input pin on the target node

    Pin names: Use exact names from the 'pins' array returned by add_blueprint_node.
    Common pins: "execute" (exec in), "then" (exec out), "ReturnValue", "self", etc.
    """
    return await _call("connect_pins", {
        "blueprint_path": blueprint_path,
        "source_node_id": source_node_id,
        "source_pin_name": source_pin_name,
        "target_node_id": target_node_id,
        "target_pin_name": target_pin_name,
    })


@mcp.tool()
async def add_blueprint_variable(
    blueprint_path: str,
    variable_name: str,
    variable_type: str,
    default_value: str = "",
) -> str:
    """Add a member variable to a Blueprint.

    Args:
        blueprint_path: Asset path of the Blueprint
        variable_name: Name for the new variable (e.g. "Health", "bIsActive")
        variable_type: Type name. Supported: "bool", "int", "float", "double", "string",
            "text", "name", "Vector", "Rotator", "Transform", or a class name for object refs.
        default_value: Optional default value as string (e.g. "true", "100", "0.5")
    """
    return await _call("add_blueprint_variable", {
        "blueprint_path": blueprint_path,
        "variable_name": variable_name,
        "variable_type": variable_type,
        "default_value": default_value,
    })


@mcp.tool()
async def compile_blueprint(blueprint_path: str) -> str:
    """Compile and save a Blueprint. Call this after making graph changes.

    Args:
        blueprint_path: Asset path of the Blueprint to compile
    """
    return await _call("compile_blueprint", {"blueprint_path": blueprint_path})


# ============================================================
# Widget / UMG Commands
# ============================================================

@mcp.tool()
async def add_widget_child(
    blueprint_path: str,
    widget_class: str,
    widget_name: str,
    parent_widget_name: str = "root",
    properties: dict[str, Any] | None = None,
) -> str:
    """Add a UMG widget to a Widget Blueprint's widget tree.

    Args:
        blueprint_path: Asset path of the Widget Blueprint
        widget_class: Widget class name. Options: "CanvasPanel", "VerticalBox", "HorizontalBox",
            "Button", "CheckBox", "TextBlock", "Image", "Slider", "ComboBoxString",
            "EditableTextBox", "ScrollBox", "Border", "Spacer", "SizeBox", "Overlay",
            "GridPanel", "WrapBox", "ProgressBar", "SpinBox"
        widget_name: Unique name for this widget instance
        parent_widget_name: Name of the parent widget ("root" to add to root or set as root)
        properties: Optional dict of properties (e.g. {"text": "Hello", "visibility": "Visible"})
    """
    params = {
        "blueprint_path": blueprint_path,
        "widget_class": widget_class,
        "widget_name": widget_name,
        "parent_widget_name": parent_widget_name,
    }
    if properties:
        params["properties"] = properties
    return await _call("add_widget_child", params)


@mcp.tool()
async def set_widget_property(
    blueprint_path: str,
    widget_name: str,
    property_name: str,
    value: str,
) -> str:
    """Set a property on a widget in a Widget Blueprint.

    Args:
        blueprint_path: Asset path of the Widget Blueprint
        widget_name: Name of the widget to modify
        property_name: Property name (e.g. "Text", "Visibility", "IsEnabled", "ToolTipText",
            or any UProperty name for generic reflection-based setting)
        value: Value as string (e.g. "Hello World", "Visible", "true")
    """
    return await _call("set_widget_property", {
        "blueprint_path": blueprint_path,
        "widget_name": widget_name,
        "property_name": property_name,
        "value": value,
    })


@mcp.tool()
async def bind_widget_event(
    blueprint_path: str,
    widget_name: str,
    event_name: str,
) -> str:
    """Bind a widget event (like OnClicked, OnCheckStateChanged) to Blueprint logic.
    Creates a custom event node in the graph and returns its node_id.

    Args:
        blueprint_path: Asset path of the Widget Blueprint
        widget_name: Name of the widget (e.g. "MyButton")
        event_name: Event delegate name (e.g. "OnClicked", "OnCheckStateChanged", "OnValueChanged")
    """
    return await _call("bind_widget_event", {
        "blueprint_path": blueprint_path,
        "widget_name": widget_name,
        "event_name": event_name,
    })


# ============================================================
# Input System Commands
# ============================================================

@mcp.tool()
async def create_input_action(
    path: str,
    name: str,
    value_type: str = "Digital",
) -> str:
    """Create an Enhanced Input Action asset.

    Args:
        path: Content path (e.g. "/Game/Input")
        name: Asset name (e.g. "IA_Jump")
        value_type: Input value type - "Digital" (bool), "Axis1D", "Axis2D", or "Axis3D"
    """
    return await _call("create_input_action", {"path": path, "name": name, "value_type": value_type})


@mcp.tool()
async def create_input_mapping_context(path: str, name: str) -> str:
    """Create an Enhanced Input Mapping Context asset.

    Args:
        path: Content path (e.g. "/Game/Input")
        name: Asset name (e.g. "IMC_Default")
    """
    return await _call("create_input_mapping_context", {"path": path, "name": name})


@mcp.tool()
async def add_input_mapping(
    context_path: str,
    action_path: str,
    key: str,
) -> str:
    """Add a key mapping to an Input Mapping Context.

    Args:
        context_path: Asset path of the InputMappingContext (e.g. "/Game/Input/IMC_Default")
        action_path: Asset path of the InputAction (e.g. "/Game/Input/IA_Jump")
        key: Key name (e.g. "SpaceBar", "Tab", "F1", "LeftMouseButton", "Gamepad_FaceButton_Bottom")
    """
    return await _call("add_input_mapping", {
        "context_path": context_path,
        "action_path": action_path,
        "key": key,
    })


# ============================================================
# Query / Debug Commands
# ============================================================

@mcp.tool()
async def list_assets(
    path: str = "/Game",
    class_filter: str = "",
    recursive: bool = True,
) -> str:
    """List assets in a directory in the UE5 project.

    Args:
        path: Content path to search (default: "/Game")
        class_filter: Optional class name filter (e.g. "Blueprint", "WidgetBlueprint")
        recursive: Whether to search subdirectories (default: True)
    """
    return await _call("list_assets", {"path": path, "class_filter": class_filter, "recursive": recursive})


@mcp.tool()
async def get_blueprint_graph(
    blueprint_path: str,
    graph_name: str = "EventGraph",
) -> str:
    """Read the node graph of a Blueprint. Returns all nodes, pins, and connections.

    Args:
        blueprint_path: Asset path of the Blueprint
        graph_name: Name of the graph to read (default: "EventGraph")
    """
    return await _call("get_blueprint_graph", {"blueprint_path": blueprint_path, "graph_name": graph_name})


@mcp.tool()
async def get_widget_tree(blueprint_path: str) -> str:
    """Read the widget hierarchy of a Widget Blueprint.

    Args:
        blueprint_path: Asset path of the Widget Blueprint
    """
    return await _call("get_widget_tree", {"blueprint_path": blueprint_path})


@mcp.tool()
async def get_blueprint_variables(blueprint_path: str) -> str:
    """List all member variables of a Blueprint.

    Args:
        blueprint_path: Asset path of the Blueprint
    """
    return await _call("get_blueprint_variables", {"blueprint_path": blueprint_path})


@mcp.tool()
async def ping() -> str:
    """Check if the UE5 BlueprintMCP plugin is running and responding."""
    return await _call("ping")


def main():
    mcp.run(transport="stdio")


if __name__ == "__main__":
    main()
