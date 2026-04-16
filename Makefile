AEROSPIKE_CLIENT := aerospike-client-c

OS      := $(shell uname)
ARCH    := $(shell uname -m)
PLATFORM := $(OS)-$(ARCH)

CLIENT_LIB := $(AEROSPIKE_CLIENT)/target/$(PLATFORM)/lib/libaerospike.a
CLIENT_INC := $(AEROSPIKE_CLIENT)/target/$(PLATFORM)/include

CC       := cc
CC_FLAGS := -std=gnu99 -g -Wall -fPIC -O2
CC_FLAGS += -fno-common -fno-strict-aliasing
CC_FLAGS += -D_FILE_OFFSET_BITS=64 -D_REENTRANT -D_GNU_SOURCE

CC_FLAGS += -I$(CLIENT_INC)

ifeq ($(OS),Darwin)
  CC_FLAGS += -D_DARWIN_UNLIMITED_SELECT
  ifneq ($(wildcard /opt/homebrew/include),)
    CC_FLAGS += -I/opt/homebrew/include
  endif
  ifneq ($(wildcard /opt/homebrew/opt/openssl/include),)
    CC_FLAGS += -I/opt/homebrew/opt/openssl/include
  endif
endif

LD_FLAGS :=
ifeq ($(OS),Darwin)
  ifneq ($(wildcard /opt/homebrew/lib),)
    LD_FLAGS += -L/opt/homebrew/lib
  endif
  ifneq ($(wildcard /opt/homebrew/opt/openssl/lib),)
    LD_FLAGS += -L/opt/homebrew/opt/openssl/lib
  endif
else
  LD_FLAGS += -L/usr/local/lib
  LD_FLAGS += -lrt -ldl
endif

LD_FLAGS += -lssl -lcrypto -lpthread -lyaml -lm -lz

.PHONY: all clean build-client

all: cluster_test

build-client: $(CLIENT_LIB)

$(CLIENT_LIB):
	$(MAKE) -C $(AEROSPIKE_CLIENT)

cluster_test: cluster_test.c $(CLIENT_LIB)
	$(CC) $(CC_FLAGS) -o $@ $< $(CLIENT_LIB) $(LD_FLAGS)

clean:
	rm -f cluster_test
	$(MAKE) -C $(AEROSPIKE_CLIENT) clean
