from __future__ import annotations

import copy
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/boot-hub"))
from validate_catalog import validate_catalog


SCHEMA = json.loads((ROOT / "boot-hub/catalog.schema.json").read_text(encoding="utf-8"))
CATALOG = json.loads((ROOT / "boot-hub/catalog.json").read_text(encoding="utf-8"))


class CatalogValidatorTests(unittest.TestCase):
    def installable_catalog(self):
        catalog = copy.deepcopy(CATALOG)
        project = copy.deepcopy(catalog["projects"][1])
        project["status"] = "installable"
        catalog["projects"] = [project]
        return catalog

    def test_repository_catalog_is_valid(self):
        self.assertEqual(validate_catalog(CATALOG, SCHEMA), [])

    def test_duplicate_project_ids_are_rejected(self):
        catalog = copy.deepcopy(CATALOG)
        catalog["projects"].append(copy.deepcopy(catalog["projects"][0]))
        errors = validate_catalog(catalog, SCHEMA)
        self.assertTrue(any("duplicate project ID" in error for error in errors))

    def test_installable_asset_variant_mismatch_is_rejected(self):
        catalog = self.installable_catalog()
        catalog["projects"][0]["assets"].pop()
        errors = validate_catalog(catalog, SCHEMA)
        self.assertTrue(any("asset variants must exactly match" in error for error in errors))

    def test_duplicate_asset_variant_is_rejected(self):
        catalog = self.installable_catalog()
        catalog["projects"][0]["assets"].append(
            copy.deepcopy(catalog["projects"][0]["assets"][0])
        )
        errors = validate_catalog(catalog, SCHEMA)
        self.assertTrue(any("duplicate asset variant" in error for error in errors))

    def test_inverted_protocol_range_is_rejected(self):
        catalog = self.installable_catalog()
        catalog["projects"][0]["installer_protocol_min"] = 9
        catalog["projects"][0]["installer_protocol_max"] = 2
        errors = validate_catalog(catalog, SCHEMA)
        self.assertTrue(any("installer_protocol_min exceeds" in error for error in errors))

    def test_boolean_protocol_value_is_not_treated_as_integer(self):
        catalog = self.installable_catalog()
        catalog["projects"][0]["installer_protocol_min"] = True
        errors = validate_catalog(catalog, SCHEMA)
        self.assertTrue(any("installer_protocol_min" in error for error in errors))

    def test_non_object_root_is_reported_without_crashing(self):
        errors = validate_catalog(["not", "an", "object"], SCHEMA)
        self.assertTrue(errors)

    def test_non_list_projects_is_reported_without_crashing(self):
        catalog = copy.deepcopy(CATALOG)
        catalog["projects"] = {"not": "a list"}
        errors = validate_catalog(catalog, SCHEMA)
        self.assertTrue(errors)

    def test_non_object_project_is_reported_without_crashing(self):
        catalog = copy.deepcopy(CATALOG)
        catalog["projects"] = [None, "bad"]
        errors = validate_catalog(catalog, SCHEMA)
        self.assertTrue(errors)


if __name__ == "__main__":
    unittest.main()
