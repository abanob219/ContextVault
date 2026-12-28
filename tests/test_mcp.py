"""Optional stdio integration test: real MCP client/server handshake and tools."""
import asyncio
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "build/contextvault"

@unittest.skipUnless(importlib.util.find_spec("mcp"), "Install requirements-mcp.txt")
class MCPProtocolTest(unittest.TestCase):
    def test_stdio_read_only_and_context(self):
        from mcp import ClientSession, StdioServerParameters
        from mcp.client.stdio import stdio_client

        async def exercise(db):
            params = StdioServerParameters(command=sys.executable, args=[
                str(ROOT/"mcp_bridge/server.py"), "--store", str(db), "--binary", str(BINARY)])
            async with stdio_client(params) as (reader, writer):
                async with ClientSession(reader,writer) as session:
                    await session.initialize()
                    tools = (await session.list_tools()).tools
                    self.assertEqual({t.name for t in tools},{"compile_context","revision_catalog"})
                    self.assertTrue(all(t.annotations.readOnlyHint for t in tools))
                    result = await session.call_tool("compile_context", {
                        "query":"pump pressure", "word_budget":90})
                    self.assertFalse(result.isError)
                    p = result.structuredContent
                    if p is None:
                        p = json.loads(result.content[0].text)
                    self.assertEqual(p["evidence"][0]["id"],"pump")
                    self.assertFalse(p["abstained"])
                    self.assertLessEqual(p["used"],90)
                    rejected = await session.call_tool("compile_context", {
                        "query":"pump", "word_budget":99999})
                    self.assertTrue(rejected.isError)

        with tempfile.TemporaryDirectory() as t:
            db, doc = Path(t)/"db.cvlt", Path(t)/"doc.txt"
            doc.write_text("Pump pressure requires seven bars before flow.")
            subprocess.run([BINARY,"init",db],check=True,capture_output=True)
            subprocess.run([BINARY,"ingest",db,"pump","Manual",doc],check=True,capture_output=True)
            before=db.read_bytes()
            asyncio.run(exercise(db))
            self.assertEqual(before,db.read_bytes())

if __name__ == "__main__":
    unittest.main()
