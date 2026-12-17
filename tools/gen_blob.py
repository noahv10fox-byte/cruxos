import sys
data = open(sys.argv[1], "rb").read()
out = []
out.append("#ifndef USER_HELLO_BLOB_H")
out.append("#define USER_HELLO_BLOB_H")
out.append("#include <stddef.h>")
out.append("static const unsigned char user_hello[] = {")
line = []
for b in data:
    line.append("0x%02x" % b)
    if len(line) >= 12:
        out.append("    " + ", ".join(line) + ",")
        line = []
if line:
    out.append("    " + ", ".join(line) + ",")
out.append("};")
out.append("static const unsigned int user_hello_len = %d;" % len(data))
out.append("#endif")
open(sys.argv[2], "w").write("\n".join(out) + "\n")
