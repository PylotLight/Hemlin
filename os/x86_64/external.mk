# Only the minimal CI profile installs S98storage and seeds fixture disks.
ifeq ($(BR2_HEMLIN_X86_LIVE),y)
# Live environment: keep storage probes read-only and let the live
# DHCP hook bring up Ethernet. PID 1 sets up writable state before
# entering the squashfs root.
define HEMLIN_X86_LIVE_INSTALL
	$(RM) $(addprefix $(TARGET_DIR)/etc/init.d/,S01syslogd S02klogd S40network S50crond S01live S05live S98storage)
	$(SED) '/^::sysinit:\/bin\/mount -o remount,rw \/$$/d' $(TARGET_DIR)/etc/inittab
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/S41live \
		$(TARGET_DIR)/etc/init.d/S41live
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/S99live \
		$(TARGET_DIR)/etc/init.d/S99live
	# A visible keyboard login needs its own respawn getty: the serial
	# console getty alone does not prove tty1 login (docs §7).
	$(SED) '/^tty1::/d' $(TARGET_DIR)/etc/inittab
	echo 'tty1::respawn:/sbin/getty -L tty1 0 vt100' >> $(TARGET_DIR)/etc/inittab
	# Key-only SSH: S50dropbear sources this; enrolled keys live on the
	# tmpfs /var/lib (see enroll). Keep enroll outside the overlay
	# so the later overlay copy cannot replace its executable mode.
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/dropbear.default \
		$(TARGET_DIR)/etc/default/dropbear
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/enroll \
		$(TARGET_DIR)/usr/bin/enroll
endef
TARGET_FINALIZE_HOOKS += HEMLIN_X86_LIVE_INSTALL
ifeq ($(BR2_PACKAGE_WESTON),y)
define HEMLIN_X86_GUI_INSTALL
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/hemlin-live-info \
		$(TARGET_DIR)/usr/bin/hemlin-live-info
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/hemlin-gui \
		$(TARGET_DIR)/usr/bin/hemlin-gui
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/gui-shell \
		$(TARGET_DIR)/usr/libexec/hemlin-gui-shell
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/weston.ini \
		$(TARGET_DIR)/etc/xdg/weston/weston.ini
endef
TARGET_FINALIZE_HOOKS += HEMLIN_X86_GUI_INSTALL
endif
ifeq ($(BR2_PACKAGE_EFIBOOTMGR),y)
define HEMLIN_X86_INSTALLER
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/hemlin-install \
		$(TARGET_DIR)/usr/bin/hemlin-install
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/installed-root \
		$(TARGET_DIR)/usr/libexec/hemlin-installed-root
endef
TARGET_FINALIZE_HOOKS += HEMLIN_X86_INSTALLER
endif
ifeq ($(BR2_HEMLIN_X86_NAS),y)
define HEMLIN_X86_NAS_INSTALL
	test -x "$(HEMLIN_NASD)"
	$(INSTALL) -D -m 0755 "$(HEMLIN_NASD)" $(TARGET_DIR)/usr/bin/hemlin-nasd
	$(RM) -r $(TARGET_DIR)/usr/share/hemlin/web/portal
	cd $(BR2_EXTERNAL_HEMLIN_X86_PATH)/../../web/portal && for file in index.html inventory/index.html disks/index.html users/index.html shares/index.html jobs/index.html manage/index.html login/index.html assets/*.js assets/*.wasm assets/*.css; do \
		$(INSTALL) -D -m 0644 "$$file" "$(TARGET_DIR)/usr/share/hemlin/web/portal/$$file" || exit 1; \
	done
endef
TARGET_FINALIZE_HOOKS += HEMLIN_X86_NAS_INSTALL
endif
else
# One-shot initramfs: no network stack or background services.
define HEMLIN_X86_INSTALL_CHECK
	$(RM) $(addprefix $(TARGET_DIR)/etc/init.d/,S01syslogd S02klogd S40network S50crond S99hemlin)
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/S98storage \
		$(TARGET_DIR)/etc/init.d/S98storage
	$(INSTALL) -D -m 0755 $(BR2_EXTERNAL_HEMLIN_X86_PATH)/S99hemlin \
		$(TARGET_DIR)/etc/init.d/S99hemlin
endef
TARGET_FINALIZE_HOOKS += HEMLIN_X86_INSTALL_CHECK
endif
