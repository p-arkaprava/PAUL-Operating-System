# tools/paulos.gdb - GDB start-up script used by `make debug`
set pagination off
set confirm off
set disassembly-flavor intel
file build/paulos.bin
target remote localhost:1234
break kernel_main
continue
