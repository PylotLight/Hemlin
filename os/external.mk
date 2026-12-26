# BusyBox init runs the check last. Do not need executable mode in the checkout.
define FERRITIN_INSTALL_VIRT
	$(RM) $(TARGET_DIR)/etc/init.d/S50dropbear
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_PATH)/board/virt/S98qualify \
		$(TARGET_DIR)/etc/init.d/S98qualify
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_FERRITIN_PATH)/board/virt/S99ferritin \
		$(TARGET_DIR)/etc/init.d/S99ferritin
endef
TARGET_FINALIZE_HOOKS += FERRITIN_INSTALL_VIRT

# Optional payload for ABI testing. Never start an HTTP service as root.
ifneq ($(strip $(FERRITIN_NASD)),)
define FERRITIN_INSTALL_NASD
	LC_ALL=C $(TARGET_READELF) -h "$(FERRITIN_NASD)" | grep -Eq 'Machine: +AArch64'
	$(INSTALL) -D -m 0755 "$(FERRITIN_NASD)" $(TARGET_DIR)/usr/bin/ferritin-nasd
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_FERRITIN_PATH)/../web/index.html \
		$(TARGET_DIR)/usr/share/ferritin/web/index.html
endef
else
define FERRITIN_INSTALL_NASD
	$(RM) $(TARGET_DIR)/usr/bin/ferritin-nasd $(TARGET_DIR)/usr/share/ferritin/web/index.html
endef
endif
TARGET_FINALIZE_HOOKS += FERRITIN_INSTALL_NASD

# The virtual appliance has no writable persistent seed store. Never use
# an image-wide seed or attempt to write to the read-only root.
define FERRITIN_INSTALL_SEEDRNG
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_FERRITIN_PATH)/board/virt/seedrng \
		$(TARGET_DIR)/etc/default/seedrng
endef
TARGET_FINALIZE_HOOKS += FERRITIN_INSTALL_SEEDRNG
