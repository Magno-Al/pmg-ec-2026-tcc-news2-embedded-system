################################################################################
#
# python-prediction-wheels
#
################################################################################

# Wheels oficiais do PyPI para aarch64, Python 3.12 e glibc >= 2.28; xgboost na versao do
# treino do modelo (machine_learning/edge/requirements.txt), numpy e scipy compativeis com ela.
PYTHON_PREDICTION_WHEELS_VERSION = 3.3.0
PYTHON_PREDICTION_WHEELS_SITE = https://files.pythonhosted.org/packages/47/3a/a0adcd1ee28f525bd5c9dc3ebe78a7599bf97c22866d6449f967b829e338
PYTHON_PREDICTION_WHEELS_SOURCE = xgboost-3.3.0-py3-none-manylinux_2_28_aarch64.whl
PYTHON_PREDICTION_WHEELS_NUMPY_WHEEL = numpy-2.5.5-cp312-cp312-manylinux_2_27_aarch64.manylinux_2_28_aarch64.whl
PYTHON_PREDICTION_WHEELS_SCIPY_WHEEL = scipy-1.18.1-cp312-cp312-manylinux_2_27_aarch64.manylinux_2_28_aarch64.whl
PYTHON_PREDICTION_WHEELS_EXTRA_DOWNLOADS = \
	https://files.pythonhosted.org/packages/c2/22/82184e9a5b50a4a298e9f8fe0bd8cfc483672dbfea8a3b57c78e2376b139/$(PYTHON_PREDICTION_WHEELS_NUMPY_WHEEL) \
	https://files.pythonhosted.org/packages/75/9a/2e71719f31eaefe0e3a1706c4a1ded94e664bfd95ffca2b219a671faee01/$(PYTHON_PREDICTION_WHEELS_SCIPY_WHEEL)
PYTHON_PREDICTION_WHEELS_LICENSE = Apache-2.0 (xgboost), BSD-3-Clause (numpy, scipy)
PYTHON_PREDICTION_WHEELS_DEPENDENCIES = python3 host-python3

PYTHON_PREDICTION_WHEELS_SITE_PACKAGES = \
	$(TARGET_DIR)/usr/lib/python$(PYTHON3_VERSION_MAJOR)/site-packages

# a wheel e um zip instalado como esta: nada a extrair nem a compilar
define PYTHON_PREDICTION_WHEELS_EXTRACT_CMDS
	true
endef

# Um numpy de um build anterior (python-numpy do Buildroot) misturaria arquivos de duas
# versoes: sai antes da wheel entrar.
define PYTHON_PREDICTION_WHEELS_INSTALL_TARGET_CMDS
	rm -rf $(PYTHON_PREDICTION_WHEELS_SITE_PACKAGES)/numpy \
		$(PYTHON_PREDICTION_WHEELS_SITE_PACKAGES)/numpy-*
	$(HOST_DIR)/bin/python3 -m zipfile -e \
		$(PYTHON_PREDICTION_WHEELS_DL_DIR)/$(PYTHON_PREDICTION_WHEELS_NUMPY_WHEEL) \
		$(PYTHON_PREDICTION_WHEELS_SITE_PACKAGES)
	$(HOST_DIR)/bin/python3 -m zipfile -e \
		$(PYTHON_PREDICTION_WHEELS_DL_DIR)/$(PYTHON_PREDICTION_WHEELS_SCIPY_WHEEL) \
		$(PYTHON_PREDICTION_WHEELS_SITE_PACKAGES)
	$(HOST_DIR)/bin/python3 -m zipfile -e \
		$(PYTHON_PREDICTION_WHEELS_DL_DIR)/$(PYTHON_PREDICTION_WHEELS_SOURCE) \
		$(PYTHON_PREDICTION_WHEELS_SITE_PACKAGES)
endef

$(eval $(generic-package))
