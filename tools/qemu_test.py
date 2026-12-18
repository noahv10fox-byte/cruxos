import os
import select
import socket
import subprocess
import sys
import time

iso = sys.argv[1] if len(sys.argv) > 1 else "cruxos.iso"
