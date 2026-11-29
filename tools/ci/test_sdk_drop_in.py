# SPDX-License-Identifier: GPL-3.0-only
"""MB3 regression tests; all inputs are synthetic and device-free."""
import tempfile
from pathlib import Path
import unittest
from sdk_drop_in import DROP_ID, folder_ids, remove_empty_configure_reports, verify_discovery, verify_folder_order

def descriptor():
    return {
        "id": DROP_ID, "name": "MB3 Scratch Gain", "abi_version": 2,
        "version": 1, "inputs": {"audio": "signal"},
        "outputs": {"audio": "signal"}, "parameters": {"gain": 0},
        "parameter_details": [{"id": "gain", "minimum": 0,
                               "maximum": 2, "default": 1}],
    }

class DiscoveryTests(unittest.TestCase):
    def test_missing_registration(self):
        with self.assertRaisesRegex(ValueError, "not discovered"):
            verify_discovery({"modules": []})

    def test_duplicate_registration(self):
        with self.assertRaisesRegex(ValueError, "duplicate"):
            verify_discovery({"modules": [descriptor(), descriptor()]})

    def test_wrong_descriptor(self):
        row = descriptor()
        row["parameters"] = {}
        with self.assertRaisesRegex(ValueError, "parameters"):
            verify_discovery({"modules": [row]})

    def test_positive(self):
        self.assertEqual(verify_discovery({"modules": [descriptor()]}), descriptor())

STOCK = ["essentials.adsr", "essentials.vca", "sequencing.groove"]
TREE = ["essentials.macro", DROP_ID, "guttr"]

class FolderOrderTests(unittest.TestCase):
    """The folder section follows the stock entries and equals the tree's folder IDs sorted as a whole (A123, A140)."""

    def test_drop_in_between_promoted_ids_is_accepted(self):
        # guttr has no prefix and sorts after example.*: the scratch module is not last.
        verify_folder_order(STOCK + ["essentials.macro", DROP_ID, "guttr"], set(STOCK), TREE)

    def test_drop_in_last_is_accepted(self):
        verify_folder_order(STOCK + ["essentials.macro", DROP_ID], set(STOCK), ["essentials.macro", DROP_ID])

    def test_unsorted_folder_section_refused(self):
        with self.assertRaisesRegex(ValueError, "not sorted"):
            verify_folder_order(STOCK + ["guttr", DROP_ID], set(STOCK), TREE)

    def test_stock_entry_after_folder_entry_refused(self):
        with self.assertRaisesRegex(ValueError, "stock"):
            verify_folder_order(["essentials.adsr", "essentials.vca", DROP_ID, "sequencing.groove"], set(STOCK), TREE)

    def test_drop_in_missing_from_folder_section_refused(self):
        with self.assertRaisesRegex(ValueError, "folder"):
            verify_folder_order(STOCK + ["guttr"], set(STOCK), TREE)

    def test_duplicate_folder_id_refused(self):
        with self.assertRaisesRegex(ValueError, "duplicate folder ID: guttr"):
            verify_folder_order(STOCK + ["essentials.macro", DROP_ID, "guttr", "guttr"], set(STOCK), TREE)

    def test_tree_id_missing_from_folder_section_refused(self):
        # guttr is in the scratch tree but absent from ids.
        with self.assertRaisesRegex(ValueError, "differs"):
            verify_folder_order(STOCK + ["essentials.macro", DROP_ID], set(STOCK), TREE)

    def test_extra_id_outside_tree_refused(self):
        # ghost is sorted and present in ids, but no modules/<folder>/presentation.json has it.
        with self.assertRaisesRegex(ValueError, "differs"):
            verify_folder_order(STOCK + ["essentials.macro", DROP_ID, "ghost"], set(STOCK),
                                ["essentials.macro", DROP_ID])

class FolderIdsTests(unittest.TestCase):
    def test_reads_id_of_each_folder_presentation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for folder, ident in (("beta", "example.b"), ("alpha", "example.a")):
                (root / "modules" / folder).mkdir(parents=True)
                (root / "modules" / folder / "presentation.json").write_text(
                    '{"id": "' + ident + '"}', encoding="utf-8")
            (root / "modules" / "no_presentation").mkdir()
            self.assertEqual(folder_ids(root), ["example.a", "example.b"])

class ConfigureReportsTests(unittest.TestCase):
    def test_empty_directories_removed(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "build_reports/abi2").mkdir(parents=True)
            remove_empty_configure_reports(root)
            self.assertFalse((root / "build_reports").exists())
            remove_empty_configure_reports(root)

    def test_nonempty_directory_refused(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            report = root / "build_reports/abi2/unexpected.json"
            report.parent.mkdir(parents=True)
            report.write_text("unexpected", encoding="utf-8")
            with self.assertRaises(OSError):
                remove_empty_configure_reports(root)
            self.assertEqual(report.read_text(encoding="utf-8"), "unexpected")

if __name__ == "__main__":
    unittest.main()
