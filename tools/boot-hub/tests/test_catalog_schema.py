from __future__ import annotations

import copy
import importlib.util
import json
from pathlib import Path
import unittest

from jsonschema import Draft202012Validator, FormatChecker

validator_path = Path(__file__).resolve().parents[1] / "validate_catalog.py"
spec = importlib.util.spec_from_file_location("validate_catalog", validator_path)
assert spec is not None and spec.loader is not None
validator_module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(validator_module)
validate_catalog = validator_module.validate_catalog


ROOT = Path(__file__).resolve().parents[3]
SCHEMA = json.loads((ROOT / "boot-hub/catalog.schema.json").read_text(encoding="utf-8"))
CATALOG = json.loads((ROOT / "boot-hub/catalog.json").read_text(encoding="utf-8"))


class CatalogSchemaTests(unittest.TestCase):
    def setUp(self) -> None:
        self.catalog = copy.deepcopy(CATALOG)

    def installable_project(self) -> dict:
        self.catalog["catalog_sequence"] = "1"
        project = copy.deepcopy(self.catalog["projects"][1])
        project["status"] = "installable"
        project["variants"] = ["ospi", "qspi"]
        project["installer_protocol_min"] = 1
        project["installer_protocol_max"] = 2
        project["assets"] = [
            {"variant": "ospi", "url": "https://example.invalid/ospi.bin",
             "size": 1024, "sha256": "a" * 64},
            {"variant": "qspi", "url": "https://example.invalid/qspi.bin",
             "size": 1024, "sha256": "b" * 64},
        ]
        return project

    def test_published_catalog_is_valid(self) -> None:
        self.assertEqual(validate_catalog(self.catalog, SCHEMA), [])

    def test_project_id_must_fit_the_device_registry_record(self) -> None:
        project = copy.deepcopy(self.catalog["projects"][0])
        project["id"] = "a" + "b" * 31
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_project_id_cannot_end_with_hyphen(self) -> None:
        project = copy.deepcopy(self.catalog["projects"][0])
        project["id"] = "radio-"
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_duplicate_project_id_is_rejected(self) -> None:
        duplicate = copy.deepcopy(self.catalog["projects"][0])
        duplicate["name"] = "Duplicate ID"
        self.catalog["projects"].append(duplicate)
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_installable_entry_with_matching_assets_is_valid(self) -> None:
        self.catalog["projects"] = [self.installable_project()]
        self.assertEqual(validate_catalog(self.catalog, SCHEMA), [])

    def test_installable_image_size_must_be_word_aligned(self) -> None:
        project = self.installable_project()
        project["assets"][0]["size"] = 5
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_installable_entry_requires_nonempty_variants(self) -> None:
        project = self.installable_project()
        project["variants"] = []
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_installable_entry_requires_nonempty_assets(self) -> None:
        project = self.installable_project()
        project["assets"] = []
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_asset_variants_must_match_project_variants(self) -> None:
        project = self.installable_project()
        project["assets"].pop()
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_duplicate_asset_variant_is_rejected(self) -> None:
        project = self.installable_project()
        project["assets"][1]["variant"] = "ospi"
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_malformed_variant_types_fail_without_crashing(self) -> None:
        project = self.installable_project()
        project["variants"] = [{"unexpected": "object"}]
        project["assets"][0]["variant"] = ["not-a-string"]
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))

    def test_minimum_protocol_cannot_exceed_maximum(self) -> None:
        project = self.installable_project()
        project["installer_protocol_min"] = 3
        project["installer_protocol_max"] = 2
        self.catalog["projects"] = [project]
        self.assertTrue(validate_catalog(self.catalog, SCHEMA))


if __name__ == "__main__":
    unittest.main()
