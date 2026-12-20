# .pyw launcher: runs the relay with pythonw (no console), outside any
# shell's job object when started via explorer.exe.
import runpy
import sys
import os

sys.argv[0] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "udp_relay.py")
runpy.run_path(sys.argv[0], run_name="__main__")
