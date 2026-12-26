# No network stack or background services in this one-shot initramfs.
define FERRITIN_X86_INSTALL_CHECK
	$(RM) $(addprefix $(TARGET_DIR)/etc/init.d/,S01syslogd S02klogd S40network S50crond)
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S98storage \
		$(TARGET_DIR)/etc/init.d/S98storage
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_X86_PATH)/S99ferritin \
		$(TARGET_DIR)/etc/init.d/S99ferritin
endef
TARGET_FINALIZE_HOOKS += FERRITIN_X86_INSTALL_CHECK
