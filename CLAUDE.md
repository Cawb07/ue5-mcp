# CLAUDE.md — UE5 Blueprint MCP Server

## Architecture Overview

```
Claude Code ←(stdio)→ Python MCP Server ←(TCP, length-prefixed JSON-RPC)→ UE5 C++ Editor Plugin → UE5 Editor APIs
```

Two components:
1. **`BlueprintMCP/`** — C++ UE5 Editor plugin. Opens a TCP server on `localhost:8765` inside the UE5 Editor. Receives JSON-RPC 2.0 commands and executes UE5 Blueprint manipulation APIs on the Game Thread.
2. **`server/`** — Python MCP server using FastMCP over stdio transport. Translates MCP tool calls into TCP commands forwarded to the plugin.

## Setting Up for a New UE5 Project

### 1. Install the C++ Plugin

Copy the `BlueprintMCP/` folder into your UE5 project's `Plugins/` directory:
```
YourProject/
  Plugins/
    BlueprintMCP/     ← copy here
  Content/
  Source/
  YourProject.uproject
```

Add the plugin to your `.uproject` file's `Plugins` array:
```json
{
  "Name": "BlueprintMCP",
  "Enabled": true
}
```

### 2. Build the Plugin

Use UnrealBuildTool (adjust paths for your UE5 installation):
```bash
"F:/UE_5.5/Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.exe" \
  YourProjectEditor Win64 Development \
  "-Project=F:/Unreal Projects/YourProject/YourProject.uproject" \
  -WaitMutex
```

### 3. Install the Python MCP Server

Requires Python 3.10+. Using `uv`:
```bash
cd server/
uv pip install -e .
```

Or with pip:
```bash
cd server/
pip install -e .
```

### 4. Register with Claude Code

```bash
claude mcp add --transport stdio ue5-blueprint -- uv run --python 3.12 --directory "F:/Unreal Projects/ue5-mcp/server" python ue5_mcp_server.py
```

### 5. Launch UE5 Editor

The BlueprintMCP plugin starts its TCP server automatically when the editor loads. Launch the editor first, then Claude Code can use the MCP tools.

```bash
"F:/UE_5.5/Engine/Binaries/Win64/UnrealEditor.exe" "F:/Unreal Projects/YourProject/YourProject.uproject"
```

Wait for the editor to fully load — the TCP server on port 8765 won't be available until module startup completes. You can check readiness with:
```bash
netstat -an | grep 8765
```

## Protocol Details

- **Transport**: Raw TCP on `localhost:8765` (NOT WebSocket)
- **Framing**: 4-byte little-endian uint32 length prefix, followed by JSON payload
- **Protocol**: JSON-RPC 2.0 (`{"jsonrpc": "2.0", "id": N, "method": "...", "params": {...}}`)
- **Threading**: All UE5 API calls execute on the Game Thread via `FTSTicker`. The TCP listener polls for data each tick.

## Available Commands

### Asset Commands
| Command | Description | Key Params |
|---------|-------------|------------|
| `create_blueprint` | Create a new Blueprint asset | `path`, `name`, `parent_class` |
| `create_widget_blueprint` | Create a Widget Blueprint | `path`, `name` |
| `duplicate_asset` | Duplicate an asset | `source_path`, `dest_path`, `dest_name` |
| `delete_asset` | Delete an asset | `asset_path` |

### Blueprint Graph Commands
| Command | Description | Key Params |
|---------|-------------|------------|
| `add_blueprint_node` | Add a node to a Blueprint graph | `blueprint_path`, `node_type`, `target_class`, `function_name`, etc. |
| `remove_blueprint_node` | Remove a node from a graph | `blueprint_path`, `node_id` |
| `connect_pins` | Wire two node pins together | `blueprint_path`, `source_node_id`, `source_pin_name`, `target_node_id`, `target_pin_name` |
| `add_blueprint_variable` | Add a member variable | `blueprint_path`, `variable_name`, `variable_type` |
| `compile_blueprint` | Compile and save a Blueprint | `blueprint_path` |

### Supported Node Types for `add_blueprint_node`
`CallFunction`, `Event`, `CustomEvent`, `EnhancedInputAction`, `Branch`, `VariableGet`, `VariableSet`, `Cast`, `CreateWidget`, `Select`, `SpawnActor`

### Widget Commands
| Command | Description | Key Params |
|---------|-------------|------------|
| `add_widget_child` | Add a UMG widget to widget tree | `blueprint_path`, `widget_class`, `widget_name`, `parent_widget_name` |
| `set_widget_property` | Set a property on a widget | `blueprint_path`, `widget_name`, `property_name`, `value` |
| `bind_widget_event` | Bind a widget event to a custom event node | `blueprint_path`, `widget_name`, `event_name` |

### Input Commands
| Command | Description | Key Params |
|---------|-------------|------------|
| `create_input_action` | Create an Enhanced Input Action | `path`, `name`, `value_type` |
| `create_input_mapping_context` | Create an Input Mapping Context | `path`, `name` |
| `add_input_mapping` | Add a key mapping to a context | `context_path`, `action_path`, `key` |

### Query Commands
| Command | Description | Key Params |
|---------|-------------|------------|
| `list_assets` | List assets in a directory | `path`, `class_filter`, `recursive` |
| `get_blueprint_graph` | Read all nodes/pins/connections | `blueprint_path`, `graph_name` |
| `get_widget_tree` | Read widget hierarchy | `blueprint_path` |
| `get_blueprint_variables` | List Blueprint member variables | `blueprint_path` |
| `ping` | Health check | _(none)_ |

## Workflow for Building Blueprint Logic

The typical workflow for creating Blueprint functionality via MCP:

1. **Create assets** (`create_widget_blueprint`, `create_blueprint`)
2. **Add widgets** to Widget Blueprints (`add_widget_child`, `set_widget_property`)
3. **Bind widget events** (`bind_widget_event`) — returns a `node_id` for the custom event
4. **Add function call nodes** (`add_blueprint_node` with `node_type: "CallFunction"`)
5. **Wire execution chain** (`connect_pins` — white exec wires: `then` → `execute`)
6. **Wire data connections** (`connect_pins` — blue data wires: `ReturnValue` → input pin)
7. **Compile** (`compile_blueprint`) — always compile after making changes
8. **Verify** (`get_blueprint_graph`) — inspect the graph to confirm wiring

### Pin Naming Conventions
- Execution input: `execute`
- Execution output: `then`
- Function return: `ReturnValue`
- Object target: `self`
- Widget variable getter output: the widget's variable name (e.g., `SliderMouseSensitivity`)

Always check the `pins` array returned by `add_blueprint_node` to get exact pin names.

## Mistakes Made & Lessons Learned

### UE 5.5 C++ Compilation Issues

**`FTSTicker::FDelegateHandle` is NOT `FDelegateHandle`**
In UE 5.5, these are different types. `FTSTicker::FDelegateHandle` is a `TWeakPtr<FElement>`, not the classic delegate handle. Use `FTSTicker::FDelegateHandle` for ticker callbacks and include `"Containers/Ticker.h"`.

**`ANY_PACKAGE` is deprecated**
`FindObject<UClass>(ANY_PACKAGE, *ClassName)` won't compile in UE 5.5. Use `UClass::TryFindTypeSlow<UClass>(ClassName)` instead. This applies everywhere you need to find a UClass by name string.

**`K2Node_CreateWidget.h` is private to UMGEditor**
The header lives under `Editor/UMGEditor/Private/Nodes/` and cannot be included by plugins. Instead of directly creating `UK2Node_CreateWidget`, use a `CallFunction` node targeting `UWidgetBlueprintLibrary::Create`.

**`K2Node_MakeLiteralString.h` doesn't exist**
This file does not exist in UE 5.5. Don't try to include it.

**`FKey` most-vexing parse**
`FKey Key(FName(*KeyStr));` is parsed as a function declaration. Fix with brace initialization: `FKey Key{FName{*KeyStr}};`

**Missing modules in Build.cs**
- `InputBlueprintNodes` — required for `K2Node_EnhancedInputAction.h`
- `EditorScriptingUtilities` — required for `UEditorAssetLibrary.h` (also needs plugin dependency in `.uplugin`)

**Missing explicit includes**
- `"InputAction.h"` — needed for `UInputAction` (only forward-declared in `K2Node_EnhancedInputAction.h`)
- `"Blueprint/UserWidget.h"` — needed for `UUserWidget::StaticClass()`

**`UEditorAssetLibrary::DuplicateAsset()` returns `UObject*`, not `bool`**
Check `!= nullptr` instead of treating the return value as boolean.

**`WidgetBlueprintFactory.h` include path**
Use `"WidgetBlueprintFactory.h"` — NOT `"UMGEditor/Public/WidgetBlueprintFactory.h"`. The actual file lives in `Editor/UMGEditor/Classes/`.

### Blueprint Graph Manipulation Pitfalls

**Function name ambiguity — `GetValue` on Slider vs RadialSlider**
When calling `add_blueprint_node` with `CallFunction` to find `GetValue`, the broad class search may resolve to `URadialSlider::GetValue` instead of `USlider::GetValue`. The function search iterates all classes and stops at the first match. Use a function unique to the intended class (e.g., `GetNormalizedValue` for `USlider`) or provide the exact `target_class` (e.g., `"USlider"` not just `"Slider"`).

**`Conv_FloatToString` creates a node with 0 pins**
This function apparently doesn't resolve correctly in UE 5.5's Blueprint graph. Use `BuildString_Double` from `UKismetStringLibrary` instead, or better yet, avoid string conversion entirely and call the target function directly with the float value.

**Blueprint-generated classes can't be found by simple name**
Calling `Cast` or `CallFunction` with `target_class: "BP_FirstPersonCharacter"` fails because Blueprint-generated classes live under `/Script/ProjectName.BP_FirstPersonCharacter_C` and aren't findable via `TryFindTypeSlow`. If you need to call functions on a Blueprint class, use the C++ parent class instead (e.g., `APlayerController` instead of `BP_FirstPersonCharacter`).

**Orphaned nodes cause compile errors**
If a node is created but wiring fails (e.g., wrong function found, broken pins), the orphaned node persists in the graph and may cause compile errors. Always clean up failed nodes with `remove_blueprint_node`. The `remove_blueprint_node` command calls `BreakAllNodeLinks()` before removing to prevent dangling references.

**No disconnect/unwire command**
There is currently no command to disconnect a specific pin connection. The only option is `remove_blueprint_node` which removes the entire node. Connecting a new wire to an exec pin that already has a connection will replace the old connection (exec pins are single-connection). Data pins can have multiple connections.

**Always compile after changes**
The Blueprint must be compiled (`compile_blueprint`) after any graph modifications for changes to take effect. The compile result includes `has_errors` to check for problems.

### Python / MCP Setup Issues

**Python version**
The MCP SDK (`mcp>=1.0.0`) requires Python 3.10+. If the system only has Python 2.7, use `uv` to install a modern Python: `uv python install 3.12`.

**hatchling flat layout detection**
When using hatchling as the build backend with a flat module layout (`.py` files directly in `server/`), hatchling won't auto-detect the package. Add to `pyproject.toml`:
```toml
[tool.hatch.build.targets.wheel]
packages = ["."]
```

**MCP server stdio transport**
The MCP server uses stdio transport (stdin/stdout for communication with Claude Code). All debug logging must go to stderr (`print(..., file=sys.stderr)`) — anything on stdout interferes with the MCP protocol.

## Plugin File Structure

```
BlueprintMCP/
├── BlueprintMCP.uplugin
└── Source/BlueprintMCP/
    ├── BlueprintMCP.Build.cs
    ├── Public/
    │   ├── BlueprintMCPModule.h
    │   ├── BlueprintMCPServer.h
    │   └── BlueprintMCPCommands.h
    └── Private/
        ├── BlueprintMCPModule.cpp
        ├── BlueprintMCPServer.cpp
        ├── BlueprintMCPCommands.cpp       ← Execute() router + helpers
        └── Commands/
            ├── AssetCommands.cpp           ← create/delete/duplicate
            ├── BlueprintGraphCommands.cpp  ← nodes, pins, variables, compile
            ├── WidgetCommands.cpp          ← UMG widget tree manipulation
            ├── InputCommands.cpp           ← Enhanced Input assets
            └── QueryCommands.cpp           ← list/read/inspect
```

## Testing Connectivity

Quick test with a Python one-liner after the editor is running:
```python
import asyncio, json, struct

async def ping():
    r, w = await asyncio.open_connection("127.0.0.1", 8765)
    req = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "ping", "params": {}}).encode()
    w.write(struct.pack("<I", len(req)) + req)
    await w.drain()
    hdr = await r.read(4)
    length = struct.unpack("<I", hdr)[0]
    data = await r.read(length)
    print(json.loads(data))
    w.close()

asyncio.run(ping())
```

Expected: `{"jsonrpc": "2.0", "id": 1, "result": {"success": true, "message": "pong"}}`

## Restarting the MCP Server

The MCP system has **two components** that may need restarting independently:

### 1. Python MCP Server (stdio bridge)
This is the Python process that Claude Code communicates with. It translates MCP tool calls into TCP commands for the UE5 plugin.

**When to restart**: If MCP tools stop responding, return connection errors, or Claude Code reports MCP server issues.

**How to restart**:
- The Python MCP server is managed by Claude Code as a child process. Restarting Claude Code itself will restart the Python server.
- Alternatively, use `/mcp` in Claude Code to check server status and reconnect.
- If the server is stuck, kill any orphaned Python processes: `taskkill /F /IM python.exe` (Windows) then restart Claude Code.

### 2. UE5 BlueprintMCP Plugin (TCP server on port 8765)
This is the C++ plugin inside the UE5 Editor that listens on `localhost:8765`.

**When to restart**: If the TCP port is not responding (test with `netstat -an | findstr 8765`).

**How to restart**:
- The plugin starts automatically when the UE5 Editor launches. **Closing and reopening the editor** is the only way to restart the TCP server.
- If port 8765 is occupied by an orphaned process: `netstat -ano | findstr 8765` to find the PID, then `taskkill /F /PID <pid>`.

### Common Issues
- **"Connection refused" from Python server**: The UE5 Editor hasn't finished loading yet, or the editor was closed. The TCP server on port 8765 only becomes available after the editor fully initializes. Wait for the editor to finish loading, then retry.
- **MCP tools work but return stale data**: The plugin caches nothing — if data seems stale, it may be a Blueprint compile issue. Run `compile_blueprint` to ensure changes are committed.
- **Editor crash leaves port occupied**: If UE5 crashes, port 8765 may remain bound briefly. Wait ~30 seconds or kill the orphaned process before relaunching the editor.
