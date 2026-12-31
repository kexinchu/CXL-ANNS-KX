# disable the nvme device driver for pcie device
echo -n "0000:3e:00.0"> /sys/bus/pci/devices/0000\:3e\:00.0/driver/unbind 

# lo8a device driver
insmod ./host/mem2nvme.ko 
insmod ./host/nvmex.ko 

# find altera:0000, it can be 15 or 16, and enable it, then can issue io for test.

lspci -vvvvvvv -s 8a:00.0 |head
setpci -s 8a:00.0 COMMAND=0x02
lspci -vvvvvvv -s 8a:00.0 |head 
devmem2 0x22f000000000

