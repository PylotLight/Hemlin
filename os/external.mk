# BusyBox init runs the check last. Do not need executable mode in the checkout.
define HEMLIN_INSTALL_VIRT
	$(RM) $(addprefix $(TARGET_DIR)/etc/init.d/,S50dropbear S99hemlin)
	$(RM) $(TARGET_DIR)/usr/bin/hemlin-nasd $(TARGET_DIR)/usr/share/hemlin/web/index.html
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/S98qualify \
		$(TARGET_DIR)/etc/init.d/S98qualify
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/S99hemlin \
		$(TARGET_DIR)/etc/init.d/S99hemlin
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_VIRT

# Optional payload for ABI testing. Never start an HTTP service as root.
ifneq ($(strip $(HEMLIN_NASD)),)
define HEMLIN_INSTALL_NASD
	LC_ALL=C $(TARGET_READELF) -h "$(HEMLIN_NASD)" | grep -Eq 'Machine: +AArch64'
	$(INSTALL) -D -m 0755 "$(HEMLIN_NASD)" $(TARGET_DIR)/usr/bin/hemlin-nasd
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_HEMLIN_PATH)/../web/index.html \
		$(TARGET_DIR)/usr/share/hemlin/web/index.html
endef
else
define HEMLIN_INSTALL_NASD
	$(RM) $(TARGET_DIR)/usr/bin/hemlin-nasd $(TARGET_DIR)/usr/share/hemlin/web/index.html
endef
endif
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_NASD

# The runtime has its own build directory. Start Docker only after the
# persistent disk, writable configuration and cgroup hierarchy are ready.
ifneq ($(strip $(HEMLIN_K3S)),)
define HEMLIN_INSTALL_RUNTIME
	$(RM) $(TARGET_DIR)/etc/init.d/S60dockerd
	$(INSTALL) -D -m 0755 "$(HEMLIN_K3S)" $(TARGET_DIR)/usr/bin/k3s
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/S96host \
		$(TARGET_DIR)/etc/init.d/S96host
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/restore-nas \
		$(TARGET_DIR)/usr/libexec/hemlin-restore-nas
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/losetup \
		$(TARGET_DIR)/usr/libexec/hemlin-nas/losetup
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/workloads \
		$(TARGET_DIR)/usr/libexec/hemlin-workloads
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_RUNTIME
endif

# The virtual appliance has no writable persistent seed store. Never use
# an image-wide seed or attempt to write to the read-only root.
define HEMLIN_INSTALL_SEEDRNG
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/seedrng \
		$(TARGET_DIR)/etc/default/seedrng
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_SEEDRNG

# Optional, uncompressed Lima 2.3.2 Linux/aarch64 payload.
ifneq ($(strip $(HEMLIN_GUESTAGENT)),)
define HEMLIN_INSTALL_GUESTAGENT
	echo "30f2bce92655d0b1115bde2f4ff1a7b052d75459762c13b65ae4692162a8bc3c  $(HEMLIN_GUESTAGENT)" | sha256sum -c -
	$(INSTALL) -D -m 0755 "$(HEMLIN_GUESTAGENT)" $(TARGET_DIR)/usr/bin/lima-guestagent
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/S97guestagent $(TARGET_DIR)/etc/init.d/S97guestagent
endef
else
define HEMLIN_INSTALL_GUESTAGENT
	$(RM) $(TARGET_DIR)/usr/bin/lima-guestagent $(TARGET_DIR)/etc/init.d/S97guestagent
endef
endif
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_GUESTAGENT
