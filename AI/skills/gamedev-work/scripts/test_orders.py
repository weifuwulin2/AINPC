"""Offline tests for orders.prepare and orders.proposals."""
import tempfile
import unittest
from pathlib import Path

from orders import Refused, prepare, proposals

STAFF = {"DS01": "dev / owner", "DS02": "dev / owner"}


def task(**kw):
    base = {"owner": "DS01", "id": "T1", "mode": "develop", "goal": "do it",
            "acceptance": ["ok"], "read": ["Source/a.cpp"],
            "write_files": ["Source/a.cpp"]}
    base.update(kw)
    return base


class OrdersTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name).resolve()
        (self.root / "Source").mkdir()
        self.src = self.root / "Source/a.cpp"
        self.src.write_text("int a = 1;\nint b = 2;\n", encoding="utf-8")

    def tearDown(self):
        self._tmp.cleanup()

    def test_prepare_ok(self):
        orders = prepare(self.root, [task(read=["Source/a.cpp"])], STAFF)
        self.assertEqual(len(orders), 1)
        order, base = orders[0]
        self.assertEqual(order["profile"], STAFF["DS01"])
        self.assertIn("Source/a.cpp", order["sources"])
        self.assertEqual(base["Source/a.cpp"], "int a = 1;\nint b = 2;\n")

    def test_duplicate_owner(self):
        with self.assertRaisesRegex(Refused, "unknown_or_duplicate_owner"):
            prepare(self.root, [task(id="T1"), task(id="T2")], STAFF)

    def test_two_writers_same_file(self):
        with self.assertRaisesRegex(Refused, "overlapping_writes"):
            prepare(self.root, [task(owner="DS01", id="T1"),
                                task(owner="DS02", id="T2")], STAFF)

    def test_review_read_only(self):
        with self.assertRaisesRegex(Refused, "review_is_read_only"):
            prepare(self.root, [task(mode="review")], STAFF)

    def test_path_escape(self):
        with self.assertRaisesRegex(Refused, "path_not_allowed"):
            prepare(self.root, [task(write_files=["Source/../Source/a.cpp"])], STAFF)

    def test_secret_material_refused(self):
        fake = "api" + "_key" + "=" + "x" * 24
        with self.assertRaisesRegex(Refused, "sensitive_or_large_material"):
            prepare(self.root, [task(goal=fake)], STAFF)

    def test_target_requires_explicit_read(self):
        with self.assertRaisesRegex(Refused, "target_requires_explicit_read"):
            prepare(self.root, [task(read=[], write_files=["Source/a.cpp"])], STAFF)

    def test_proposals_replace_and_create(self):
        order, base = prepare(self.root, [task(read=["Source/a.cpp"],
                                               write_files=["Source/a.cpp", "Source/b.cpp"])],
                              STAFF)[0]
        changed, patch = proposals(base, order["sources"], [
            {"path": "Source/a.cpp", "old": "int b = 2;", "new": "int b = 3;"},
            {"path": "Source/b.cpp", "old": "", "new": "int c = 4;\n"},
        ])
        self.assertEqual(changed["Source/a.cpp"], "int a = 1;\nint b = 3;\n")
        self.assertEqual(changed["Source/b.cpp"], "int c = 4;\n")
        self.assertIn("int b = 3;", patch)
        self.assertEqual(self.src.read_text(encoding="utf-8"), "int a = 1;\nint b = 2;\n")

    def test_proposals_out_of_scope(self):
        order, base = prepare(self.root, [task(read=["Source/a.cpp"])], STAFF)[0]
        with self.assertRaisesRegex(Refused, "write_out_of_scope"):
            proposals(base, order["sources"],
                      [{"path": "Source/other.cpp", "old": "x", "new": "y"}])

    def test_proposals_ambiguous_anchor(self):
        self.src.write_text("int a = 1;\nint a = 1;\n", encoding="utf-8")
        order, base = prepare(self.root, [task(read=["Source/a.cpp"])], STAFF)[0]
        with self.assertRaisesRegex(Refused, "ambiguous_or_unseen_anchor"):
            proposals(base, order["sources"],
                      [{"path": "Source/a.cpp", "old": "int a = 1;", "new": "int a = 2;"}])

    def test_proposals_unseen_anchor(self):
        order, base = prepare(self.root, [task(read=["Source/a.cpp#L1-L1"])], STAFF)[0]
        with self.assertRaisesRegex(Refused, "ambiguous_or_unseen_anchor"):
            proposals(base, order["sources"],
                      [{"path": "Source/a.cpp", "old": "int b = 2;", "new": "int b = 3;"}])


if __name__ == "__main__":
    unittest.main()
