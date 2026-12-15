import json
import unittest
from ipaddress import IPv4Address
from unittest.mock import patch, call

import check_route


@patch("check_route.subprocess.check_output")
class RouteTest(unittest.TestCase):
    host = IPv4Address("192.0.2.10")
    detector = IPv4Address("192.0.2.20")

    def test_expected(self, command):
        command.side_effect = ['[{"dev":"eth1","prefsrc":"192.0.2.10"}]', '[{"dev":"eth1"}]']
        self.assertEqual(check_route.check("eth1", self.host, self.detector), 0)
        query = ["ip", "-4", "-j", "route", "get", "192.0.2.20"]
        self.assertEqual(command.call_args_list, [
            call(query, text=True), call(query + ["from", "192.0.2.10"], text=True)])

    def test_conflicts(self, command):
        for dev, src, bound in [("wifi0", "192.0.2.10", "eth1"), ("eth1", "192.0.2.11", "eth1"),
                                ("eth1", "192.0.2.10", "wifi0"), ("eth1", None, "eth1")]:
            with self.subTest(dev=dev, src=src, bound=bound):
                command.side_effect = [json.dumps([dict(dev=dev, prefsrc=src)]),
                                       json.dumps([dict(dev=bound)])]
                self.assertEqual(check_route.check("eth1", self.host, self.detector), 1)

    def test_invalid_route(self, command):
        for output in ["[]", "invalid", '[{"type":"local","dev":"lo"}]', "[{},{}]"]:
            command.return_value = output
            with self.assertRaises(ValueError):
                check_route.check("eth1", self.host, self.detector)

    def test_host_is_not_detector(self, command):
        with self.assertRaises(ValueError):
            check_route.check("eth1", self.host, self.host)
        command.assert_not_called()
