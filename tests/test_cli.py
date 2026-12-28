import json
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "build/contextvault"

class TestCLI(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.db = Path(self.temp.name) / "local.cvlt"
        self.run_cli("init", self.db)

    def run_cli(self, *args, fail=False):
        result = subprocess.run([str(BINARY), *map(str, args)], capture_output=True, text=True)
        if fail:
            self.assertNotEqual(result.returncode, 0, result.stdout)
            return result.stderr
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)

    def ingest(self, slug, text, title="Reference"):
        p = Path(self.temp.name) / "data.txt"
        p.write_text(text)
        return self.run_cli("ingest", self.db, slug, title, p)

    def pack(self, query, budget=200, *options):
        return self.run_cli("compile", self.db, query, budget, *options)

    def test_revisions_idempotence_and_temporal_snapshot(self):
        a = self.ingest("pump", "Pump pressure target is nine bars.")
        self.assertEqual(a, {"revision":1,"changed":True})
        self.assertEqual(self.ingest("pump", "Pump pressure target is nine bars."), {"revision":1,"changed":False})
        self.ingest("pump", "Pump pressure target is twelve bars.")
        old = self.pack("pump pressure", 200, "--as-of", 1)
        now = self.pack("pump pressure")
        self.assertIn("nine", old["evidence"][0]["text"])
        self.assertIn("twelve", now["evidence"][0]["text"])
        self.assertEqual(old["evidence"][0]["revision"], 1)
        self.assertEqual(now["evidence"][0]["revision"], 2)
        self.assertNotEqual(old["evidence"][0]["hash"], now["evidence"][0]["hash"])
        self.assertEqual(self.run_cli("read", self.db, 1)["content"], "Pump pressure target is nine bars.")
        self.assertEqual(self.run_cli("verify", self.db)["revisions"],2)

    def test_dedup_near_duplicate(self):
        common = "Battery charging safety requires thermal inspection and current control before operation."
        self.ingest("a", common)
        self.ingest("b", common)
        self.ingest("c", common + " Record")
        self.ingest("d", "Battery storage levels require dry conditions and periodic monitoring.")
        proposed = self.pack("battery", 200)
        baseline = self.pack("battery", 200, "--baseline")
        self.assertEqual(proposed["used"],sum(e["cost"] for e in proposed["evidence"]))
        self.assertLessEqual(proposed["used"],200)
        self.assertGreater(len(baseline["evidence"]),len(proposed["evidence"]))
        self.assertIn("d",[e["id"] for e in proposed["evidence"]])
        self.assertEqual(len(proposed["evidence"]),2)

    def test_abstention(self):
        self.assertTrue(self.pack("something")["abstained"])
        self.ingest("sensor", "Temperature sensor detects heat.")
        self.assertTrue(self.pack("quantum telescope")["abstained"])
        self.assertTrue(self.pack("temperature galaxy zebra")["abstained"])
        self.assertTrue(self.pack("the and of")["abstained"])
        self.assertTrue(self.pack("temperature",0)["abstained"])

    def test_chunk_citations_and_word_boundaries(self):
        self.ingest("long", " ".join(["marker"+str(n) for n in range(200)]))
        p = self.pack("marker92",150)
        e = p["evidence"][0]
        self.assertEqual((e["first_word"],e["last_word"]),(76,165))
        self.assertEqual(e["chunk"],1)
        self.assertIn("#1:words76-165",e["citation"])
        self.assertEqual(e["text"].split()[0],"marker75")
        self.assertEqual(e["text"].split()[-1],"marker164")

    def test_fail_closed_on_corruption(self):
        self.ingest("doc","Important content")
        b = bytearray(self.db.read_bytes())
        b[-5] ^= 1
        self.db.write_bytes(b)
        self.assertIn("checksum",self.run_cli("verify",self.db,fail=True))

    def test_bounds(self):
        p = Path(self.temp.name)/"large.txt"
        p.write_bytes(b"A"*(256*1024+1))
        self.assertIn("size limit",self.run_cli("ingest",self.db,"large","Large",p,fail=True))
        p.write_bytes(b"hello \xff")
        self.assertIn("invalid",self.run_cli("ingest",self.db,"bad","Bad",p,fail=True))
        self.assertIn("id must", self.run_cli("ingest",self.db,"../oops","Bad",p,fail=True))
        self.assertIn("exceeds", self.run_cli("compile", self.db,"query",100001,fail=True))

    def test_benchmark_repeatability_and_comparison(self):
        a = self.run_cli("benchmark")
        self.assertEqual(a,self.run_cli("benchmark"))
        self.assertGreater(a["proposed"]["gold_recall"],a["baseline"]["gold_recall"])
        self.assertEqual(a["proposed"]["exact_duplicate_chunks"],0)
        self.assertGreater(a["baseline"]["exact_duplicate_chunks"],0)
        for k in ("proposed","baseline"):
            self.assertLessEqual(a[k]["budget_units_used"],a["budget_per_query"]*a["queries"])

if __name__ == "__main__":
    unittest.main()
