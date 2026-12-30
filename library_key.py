import winreg
from interpret import TOKEN

def machine_key():
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                r"SYSTEM\CurrentControlSet\Control\Session Manager\Environment") as key:
            return winreg.QueryValueEx(key, TOKEN)[0]
    except OSError:
        return ""
