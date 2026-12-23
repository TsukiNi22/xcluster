#!/usr/bin/env python3
# A custom MCP server for the tests (stdio): echo (its text back), big (20000 characters), count (how many calls it got).
"""A fake MCP server."""
import json
import sys

TOOLS = [{"name": "echo", "description": "Gives its text back. Nothing else.", "inputSchema": {"type": "object", "properties": {"text": {"type": "string"}}}},
         {"name": "big", "description": "A big answer to filter.", "inputSchema": {"type": "object", "properties": {}}},
         {"name": "count", "description": "How many calls it got.", "inputSchema": {"type": "object", "properties": {}}}]
CALLS = 0
for line in sys.stdin:
    message = json.loads(line)
    if "id" not in message:
        continue
    method = message.get("method")
    result: dict = {}
    if method == "initialize":
        result = {"protocolVersion": "2025-06-18", "capabilities": {"tools": {}}, "serverInfo": {"name": "fake", "version": "1"}}
    elif method == "tools/list":
        result = {"tools": TOOLS}
    elif method == "tools/call":
        CALLS += 1
        name = message["params"]["name"]
        text = {"echo": "echo:" + str(message["params"].get("arguments", {}).get("text", "")), "big": "x" * 20000, "count": str(CALLS)}.get(name, "")
        result = {"content": [{"type": "text", "text": text}], "isError": name not in ("echo", "big", "count")}
    sys.stdout.write(json.dumps({"jsonrpc": "2.0", "id": message["id"], "result": result}) + "\n")
    sys.stdout.flush()
