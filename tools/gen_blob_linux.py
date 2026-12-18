import sys
data = open(sys.argv[1], "rb").read()
out = []
out.append("#ifndef LINUX_HELLO_BLOB_H")
out.append("#define LINUX_HELLO_BLOB_H")
out.append("static const unsigned char linux_hello_blob[] = {")
line = []
for b in data:
    line.append("0x%02x" % b)
    if len(line) >= 12:
        out.append("    " + ", ".join(line) + ",")
        line = []
if line:
    out.append("    " + ", ".join(line) + ",")
out.append("};")
out.append("static const unsigned int linux_hello_blob_len = %d;" % len(data))
out.append("#endif")
open(sys.argv[2], "w").write("\n".join(out) + "\n")
