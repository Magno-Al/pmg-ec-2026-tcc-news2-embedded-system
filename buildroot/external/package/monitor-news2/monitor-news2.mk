################################################################################
#
# monitor-news2
#
################################################################################

MONITOR_NEWS2_VERSION = local
# o .mk e lido mesmo com o pacote desligado; sem o fallback o parse quebra
MONITOR_NEWS2_SITE = $(or $(call qstrip,$(BR2_PACKAGE_MONITOR_NEWS2_SRCDIR)),$(TOPDIR)/dl)
MONITOR_NEWS2_SITE_METHOD = local
MONITOR_NEWS2_LICENSE = Proprietary
MONITOR_NEWS2_SUPPORTS_IN_SOURCE_BUILD = NO
# o site e software/: o app compila em monitor-news2/ e inclui ../ppg-pipeline
MONITOR_NEWS2_SUBDIR = monitor-news2
MONITOR_NEWS2_DEPENDENCIES = qt6base qt6declarative

# so o app e a biblioteca do pipeline vao para a imagem; builds locais e bases de dados nao
MONITOR_NEWS2_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = \
	--exclude /bringup \
	--exclude /monitor-news2/build* \
	--exclude /monitor-news2/.qtcreator \
	--exclude /ppg-pipeline/build \
	--exclude /ppg-pipeline/data \
	--exclude /ppg-pipeline/debug_output

# MONITOR_NEWS2_HARDWARE: no equipamento os sinais vêm do MAX30102 (pela /dev/i2c-1), não do mock
MONITOR_NEWS2_CONF_OPTS = -DQT_HOST_PATH=$(HOST_DIR) -DMONITOR_NEWS2_HARDWARE=ON

# os testes (tst_*) rodam no PC; no alvo so o executavel
MONITOR_NEWS2_BUILD_OPTS = --target monitor-news2

# o preditor do machine_learning (prediction/, chamado pelo app num processo Python)
define MONITOR_NEWS2_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(MONITOR_NEWS2_BUILDDIR)/monitor-news2 \
		$(TARGET_DIR)/root/monitor-news2
	rm -rf $(TARGET_DIR)/usr/share/monitor-news2/prediction
	mkdir -p $(TARGET_DIR)/usr/share/monitor-news2
	cp -a $(@D)/monitor-news2/prediction $(TARGET_DIR)/usr/share/monitor-news2/prediction
	find $(TARGET_DIR)/usr/share/monitor-news2/prediction -name __pycache__ -prune \
		-exec rm -rf {} +
endef

# sobe a interface no boot; parar: /etc/init.d/S99monitor-news2 stop
define MONITOR_NEWS2_INSTALL_INIT_SYSV
	$(INSTALL) -D -m 0755 $(MONITOR_NEWS2_PKGDIR)/S99monitor-news2 \
		$(TARGET_DIR)/etc/init.d/S99monitor-news2
endef

$(eval $(cmake-package))
