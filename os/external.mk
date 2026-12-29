# The same two lines go into the immutable root and the deploy manifest.
# Build only the service set selected by the target. Fail before publication
# if a required executable is absent or built for the wrong architecture.
HEMLIN_PAYLOAD = kernel+rootfs
ifeq ($(HEMLIN_TARGET),sbc-minimal)
HEMLIN_PAYLOAD += nasd portal
else ifeq ($(HEMLIN_TARGET),cloud-base)
HEMLIN_PAYLOAD += ssh nasd portal
else ifeq ($(HEMLIN_TARGET),nas-full)
HEMLIN_PAYLOAD += ssh nasd portal
else ifeq ($(HEMLIN_TARGET),runtime)
HEMLIN_PAYLOAD += ssh docker k3s
endif
ifneq ($(strip $(HEMLIN_THORN)),)
HEMLIN_PAYLOAD += thorn
endif

define HEMLIN_INSTALL_VIRT
	test "$(HEMLIN_TARGET)" = sbc-minimal || test "$(HEMLIN_TARGET)" = cloud-base || test "$(HEMLIN_TARGET)" = nas-full || test "$(HEMLIN_TARGET)" = runtime || test "$(HEMLIN_TARGET)" = bootstrap
	$(RM) $(TARGET_DIR)/usr/libexec/thorn-import $(TARGET_DIR)/usr/share/hemlin/release.der $(TARGET_DIR)/usr/libexec/hemlin-bootstrap
	$(RM) -r $(TARGET_DIR)/usr/share/hemlin/web $(TARGET_DIR)/usr/libexec/hemlin-nas
	$(RM) $(TARGET_DIR)/usr/libexec/hemlin-restore-nas
	$(RM) $(addprefix $(TARGET_DIR)/etc/init.d/,S50dropbear S60dockerd S98qualify)
	$(RM) $(addprefix $(TARGET_DIR)/usr/bin/,hemlin-nasd k3s thorn)
	$(RM) $(TARGET_DIR)/usr/share/hemlin/web/index.html $(TARGET_DIR)/usr/libexec/hemlin-workloads
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/S99hemlin $(TARGET_DIR)/etc/init.d/S99hemlin
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/S96host $(TARGET_DIR)/etc/init.d/S96host
	LC_ALL=C $(TARGET_READELF) -h "$(HEMLIN_RECONCILE)" | grep -Eq 'Machine: +AArch64'
	$(INSTALL) -D -m 0755 "$(HEMLIN_RECONCILE)" $(TARGET_DIR)/usr/libexec/hemlin-reconcile
	mkdir -p $(TARGET_DIR)/usr/share/hemlin
	printf 'target=%s\npayload=%s\n' "$(HEMLIN_TARGET)" "$(subst $(space),+,$(strip $(HEMLIN_PAYLOAD)))" > $(TARGET_DIR)/usr/share/hemlin/MANIFEST
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_VIRT

ifeq ($(HEMLIN_TARGET),bootstrap)
define HEMLIN_INSTALL_BOOTSTRAP
	test -z "$(HEMLIN_THORN)$(HEMLIN_GUESTAGENT)"
	test -x $(TARGET_DIR)/usr/sbin/dropbear
	LC_ALL=C $(TARGET_READELF) -h "$(HEMLIN_IMPORT)" | grep -Eq 'Machine: +AArch64'
	$(INSTALL) -D -m 0755 "$(HEMLIN_IMPORT)" $(TARGET_DIR)/usr/libexec/thorn-import
	$(INSTALL) -D -m 0644 "$(HEMLIN_RELEASE_DER)" $(TARGET_DIR)/usr/share/hemlin/release.der
	$(INSTALL) -D -m 0644 "$(HEMLIN_HEADER)" $(TARGET_DIR)/usr/share/hemlin/MANIFEST
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/bootstrap $(TARGET_DIR)/usr/libexec/hemlin-bootstrap
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_BOOTSTRAP
else ifeq ($(BR2_PACKAGE_DROPBEAR),y)
define HEMLIN_INSTALL_QUALIFY
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/S98qualify $(TARGET_DIR)/etc/init.d/S98qualify
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_QUALIFY
endif

define HEMLIN_INSTALL_PORTAL
	LC_ALL=C $(TARGET_READELF) -h "$(HEMLIN_NASD)" | grep -Eq 'Machine: +AArch64'
	$(INSTALL) -D -m 0755 "$(HEMLIN_NASD)" $(TARGET_DIR)/usr/bin/hemlin-nasd
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_HEMLIN_PATH)/../web/index.html $(TARGET_DIR)/usr/share/hemlin/web/index.html
	$(RM) -r $(TARGET_DIR)/usr/share/hemlin/web/portal
	cd $(BR2_EXTERNAL_HEMLIN_PATH)/../web/portal && for file in index.html inventory/index.html disks/index.html users/index.html shares/index.html jobs/index.html manage/index.html login/index.html assets/*.js assets/*.wasm assets/*.css; do \
		$(INSTALL) -D -m 0644 "$$file" "$(TARGET_DIR)/usr/share/hemlin/web/portal/$$file" || exit 1; \
	done
endef
ifeq ($(filter runtime bootstrap,$(HEMLIN_TARGET)),)
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_PORTAL
endif

ifeq ($(HEMLIN_TARGET),nas-full)
define HEMLIN_INSTALL_NASD
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/restore-nas $(TARGET_DIR)/usr/libexec/hemlin-restore-nas
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/losetup $(TARGET_DIR)/usr/libexec/hemlin-nas/losetup
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_NASD
else ifeq ($(HEMLIN_TARGET),runtime)
define HEMLIN_INSTALL_RUNTIME
	test -x $(TARGET_DIR)/usr/bin/dockerd
	$(INSTALL) -D -m 0755 "$(HEMLIN_K3S)" $(TARGET_DIR)/usr/bin/k3s
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/workloads $(TARGET_DIR)/usr/libexec/hemlin-workloads
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_RUNTIME
endif

ifneq ($(strip $(HEMLIN_THORN)),)
define HEMLIN_INSTALL_THORN
	LC_ALL=C $(TARGET_READELF) -h "$(HEMLIN_THORN)" | grep -Eq 'Machine: +AArch64'
	$(INSTALL) -D -m 0755 "$(HEMLIN_THORN)" $(TARGET_DIR)/usr/bin/thorn
endef
TARGET_FINALIZE_HOOKS += HEMLIN_INSTALL_THORN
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
