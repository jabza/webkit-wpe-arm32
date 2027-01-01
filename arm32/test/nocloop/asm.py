# asm.py FILE: how often the entry of JavaScriptCore's machine code interpreter for ARMv7 stands in a library:
# push {lr}; push {r7}; mov r7, sp; vpush {d14, d15}; push {r4, r5, r6, r8, r9}. Compilers never write the first two
# instructions apart, and the C loop has no such entry.
import re, sys
print(len(re.findall(rb'\x00\xb5\x80\xb4\x6f\x46\x2d\xed\x04\xeb\x2d\xe9\x70\x03', open(sys.argv[1], 'rb').read())))
