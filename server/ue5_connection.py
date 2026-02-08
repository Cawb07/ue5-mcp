"""TCP client for communicating with the UE5 BlueprintMCP plugin."""

import asyncio
import json
import struct
from typing import Any


class UE5Connection:
    """Manages a length-prefixed TCP connection to the UE5 BlueprintMCP plugin."""

    def __init__(self, host: str = "127.0.0.1", port: int = 8765):
        self.host = host
        self.port = port
        self._reader: asyncio.StreamReader | None = None
        self._writer: asyncio.StreamWriter | None = None
        self._request_id = 0
        self._lock = asyncio.Lock()

    async def connect(self) -> None:
        """Establish TCP connection to the UE5 plugin."""
        self._reader, self._writer = await asyncio.open_connection(self.host, self.port)

    async def disconnect(self) -> None:
        """Close the TCP connection."""
        if self._writer:
            self._writer.close()
            try:
                await self._writer.wait_closed()
            except Exception:
                pass
            self._writer = None
            self._reader = None

    @property
    def is_connected(self) -> bool:
        return self._writer is not None and not self._writer.is_closing()

    async def _ensure_connected(self) -> None:
        """Reconnect if not currently connected."""
        if not self.is_connected:
            await self.connect()

    async def send_command(self, method: str, params: dict[str, Any] | None = None) -> dict[str, Any]:
        """Send a JSON-RPC command and wait for the response.

        Args:
            method: The JSON-RPC method name (e.g. "create_blueprint")
            params: Method parameters

        Returns:
            The result dict from the JSON-RPC response

        Raises:
            ConnectionError: If not connected to UE5
            RuntimeError: If the server returns an error
        """
        async with self._lock:
            await self._ensure_connected()

            self._request_id += 1
            request = {
                "jsonrpc": "2.0",
                "id": self._request_id,
                "method": method,
                "params": params or {},
            }

            # Serialize and send with length prefix
            payload = json.dumps(request).encode("utf-8")
            header = struct.pack("<I", len(payload))

            self._writer.write(header + payload)
            await self._writer.drain()

            # Read response: 4-byte length prefix + JSON payload
            header_data = await self._reader.read(4)
            if len(header_data) < 4:
                await self.disconnect()
                raise ConnectionError("Connection lost while reading response header")

            response_length = struct.unpack("<I", header_data)[0]

            # Read the full payload
            response_data = b""
            while len(response_data) < response_length:
                chunk = await self._reader.read(response_length - len(response_data))
                if not chunk:
                    await self.disconnect()
                    raise ConnectionError("Connection lost while reading response body")
                response_data += chunk

            response = json.loads(response_data.decode("utf-8"))

            # Handle JSON-RPC response
            if "error" in response:
                error = response["error"]
                raise RuntimeError(f"UE5 error: {error.get('message', str(error))}")

            return response.get("result", {})
