project_name := dma_overlap
obj-m += $(project_name).o
$(project_name)-objs := src/$(project_name).o

KDIR ?= /lib/modules/$(shell uname -r)/build
BUILD_DIR = build

all:
	mkdir -p $(BUILD_DIR)
	make -C $(KDIR) M=$(PWD) modules
	# Move root-level artifacts to build/
	@mv -f *.o *.ko *.mod *.mod.c *.mod.o modules.order Module.symvers .*.cmd .module-common.o $(BUILD_DIR)/ 2>/dev/null || true
	# Move source-level intermediate files to build/
	@mv -f src/*.o src/.*.cmd $(BUILD_DIR)/ 2>/dev/null || true

clean:
	make -C $(KDIR) M=$(PWD) clean
	rm -rf $(BUILD_DIR)
	rm -f src/*.o src/.*.cmd 2>/dev/null || true

load:
	sudo insmod $(BUILD_DIR)/$(project_name).ko

unload:
	sudo rmmod $(project_name)
