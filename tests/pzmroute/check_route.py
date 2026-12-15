"""现场只读核对 Linux 路由。应用不调用此工具，不向目标发送数据。"""
import argparse
import ipaddress
import json
import subprocess
import sys


def lookup(destination, source=None):
    command = ["ip", "-4", "-j", "route", "get", str(destination)]
    if source is not None:
        command.extend(["from", str(source)])
    rows = json.loads(subprocess.check_output(command, text=True))
    if not isinstance(rows, list) or len(rows) != 1 or not isinstance(rows[0], dict):
        raise ValueError("无法确定唯一的路由结果")
    route = rows[0]
    if route.get("type", "unicast") != "unicast" or not route.get("dev"):
        raise ValueError("未找到有效单播出口")
    return route


def check(interface, host, detector):
    for address in (host, detector):
        if (address.is_unspecified or address.is_loopback or address.is_multicast
                or int(address) == 0xffffffff):
            raise ValueError("请提供实际单播 IPv4 地址")
    if host == detector:
        raise ValueError("本机与探测器地址不能相同")
    default = lookup(detector)
    selected = lookup(detector, host)
    print("未指定源地址时的出口", default["dev"], "首选源地址", default.get("prefsrc", "未知"))
    print("指定本机源地址时的出口", selected["dev"])
    if default["dev"] != interface or selected["dev"] != interface or default.get("prefsrc") != str(host):
        print("路由与预期不一致或源地址未知，请检查系统路由和接口配置。")
        return 1
    print("两次路由查询均符合预期。SDK 实际通信路径和设备可达性仍待核实。")
    return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("interface", help="界面提示中的接口名")
    parser.add_argument("host", type=ipaddress.IPv4Address, help="本机 IPv4")
    parser.add_argument("detector", type=ipaddress.IPv4Address, help="现场确认的探测器 IPv4")
    args = parser.parse_args()
    try:
        sys.exit(check(args.interface, args.host, args.detector))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print("路由查询失败，无法判断。", error, file=sys.stderr)
        sys.exit(2)
