# Storage-path applets for S98storage (docs/x86_64.md): blockdev --rereadpt
# makes the kernel rescan the partition table written in the same boot, and
# mkfs.ext2 formats the partition. Buildroot's curated busybox.config leaves
# both off; this fragment is the x86-64 tree's only local deviation.
ifeq ($(BR2_FERRITIN_X86_LIVE),y)
# Live environment: keep the BusyBox network init (S40network drives the
# udhcpc that brings Dropbear up), drop the daemons the read-only squashfs
# root has no use for, and install the copytoram switch_root script.
define FERRITIN_X86_LIVE_INSTALL
	$(RM) $(addprefix $(TARGET_DIR)/etc/init.d/,S01syslogd S02klogd S50crond)
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S98storage \
		$(TARGET_DIR)/etc/init.d/S98storage
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S41live \
		$(TARGET_DIR)/etc/init.d/S41live
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S01live \
		$(TARGET_DIR)/etc/init.d/S01live
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S99live \
		$(TARGET_DIR)/etc/init.d/S99live
endef
TARGET_FINALIZE_HOOKS += FERRITIN_X86_LIVE_INSTALL
else
# One-shot initramfs: no network stack or background services.
define FERRITIN_X86_INSTALL_CHECK
	$(RM) $(addprefix $(TARGET_DIR)/etc/init.d/,S01syslogd S02klogd S40network S50crond S99ferritin)
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S98storage \
		$(TARGET_DIR)/etc/init.d/S98storage
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S99hemlin \
		$(TARGET_DIR)/etc/init.d/S99hemlin
endef
TARGET_FINALIZE_HOOKS += FERRITIN_X86_INSTALL_CHECK
endif
