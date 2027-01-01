"""UI adapter for Browser Gamma Fix v0.9.2. No changes to the upstream correction."""
import ctypes
from ctypes import wintypes
import sys
import threading
import time


def follow(tray, desired, publish):
    # An absent owner means restore first, then stop. Never kill the watcher
    # as a substitute for its normal Off operation.
    tray.fix_enabled = False
    worker = threading.Thread(target=tray.worker, daemon=True)
    worker.start()
    while worker.is_alive():
        target = desired()
        enabled, switching = tray.fix_mode()
        if not switching:
            if enabled != bool(target):
                tray.request_fix_toggle()
            elif target is None:
                break
        publish(tray.status_text())
        time.sleep(0.2)
    tray.stop_event.set()
    worker.join(5)


def main():
    if ctypes.windll.shell32.IsUserAnAdmin():
        return 2
    import tray_gamma22 as tray
    import winreg
    user = ctypes.windll.user32
    user.GetPropW.argtypes = [wintypes.HWND, wintypes.LPCWSTR]
    user.GetPropW.restype = wintypes.HANDLE
    hwnd, cookie = int(sys.argv[1]), sys.argv[2]
    def desired():
        value = user.GetPropW(hwnd, cookie)
        return None if not value else value == 2

    if desired() is None:
        return 1
    locations = tuple(item for item in tray.supported_browser_locations() if item[0] == "Chrome")
    tray.supported_browser_locations = lambda: locations
    # The host owns distribution and restart. Never launch the standalone UI.
    tray.request_release_check = lambda *a, **kw: None
    tray.request_process_restart = tray.stop_event.set
    tray.log_path = tray.hot.configure_background_process()
    if tray.hot._instance_mutex is None:
        return 3
    tray.hot.set_status_callback(tray.set_status)
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, r"Software\Fuck-sRGB") as key:
        last = None
        def publish(status):
            nonlocal last
            if status != last:
                winreg.SetValueEx(key, cookie, 0, winreg.REG_SZ, status[:100])
                last = status
        try:
            follow(tray, desired, publish)
        finally:
            if last is not None:
                winreg.DeleteValue(key, cookie)
    return 0


if __name__ == "__main__":
    sys.exit(main())
