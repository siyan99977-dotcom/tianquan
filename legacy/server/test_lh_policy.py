import sqlite3
import unittest
from hx_app_policy import app_config, version_allowed


class LhPolicyTest(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.db.row_factory = sqlite3.Row
        self.db.execute("CREATE TABLE announcements(id INTEGER PRIMARY KEY,title TEXT,body TEXT,active INTEGER)")
        self.values = {"latest_code": 8, "min_code": 7, "latest_version": "1.8.0",
                       "force_update": False, "download_url": "https://example.com/hx"}

    def tearDown(self):
        self.db.close()

    def config(self):
        return app_config(self.db, lambda db: self.values)

    def test_release_and_force_update(self):
        c = self.config()
        self.assertTrue(version_allowed("7", c))
        self.assertFalse(version_allowed("6", c))
        self.values["force_update"] = True
        self.assertFalse(version_allowed("7", self.config()))
        self.assertTrue(version_allowed("8", self.config()))

    def test_missing_and_invalid_version(self):
        for value in (None, "", "-1", "0", "7.0", "7x", " 7", "７", "999999999999"):
            self.assertFalse(version_allowed(value, self.config()))

    def test_active_announcement_changes_without_restart(self):
        self.assertEqual(self.config()["announcement"], "")
        self.db.executemany("INSERT INTO announcements VALUES(?,?,?,?)",
                            [(1,"旧公告","旧内容",0),(2,"通知","新内容",1)])
        self.assertEqual(self.config()["announcement_id"], "2")
        self.assertEqual(self.config()["announcement"], "通知\n新内容")
        self.db.execute("DELETE FROM announcements WHERE id=2")
        self.assertEqual(self.config()["announcement"], "")

    def test_invalid_policy_fails_closed(self):
        self.values["min_code"] = 9
        with self.assertRaises(ValueError):
            self.config()


if __name__ == "__main__":
    unittest.main()
