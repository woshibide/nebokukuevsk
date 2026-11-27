OF_ROOT ?= ../of_v0.12.1_osx_release
override OF_ROOT := $(abspath $(OF_ROOT))

# Isolate project dependencies from archived builds which contain absolute paths.
override OF_PROJECT_OBJ_OUTPUT_PATH = obj/of-0.12.1/$(PLATFORM_LIB_SUBPATH)/$(TARGET_NAME)/
export MAC_OS_MIN_VERSION = 11.5
