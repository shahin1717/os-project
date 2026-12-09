# Build, test or clean all three versions from the project root.
#   make          build v1, v2 and v3
#   make test     run the three trace tests (about 80 s)
#   make clean    remove binaries and output/ folders

VERSIONS = v1 v2 v3

all:
	@for v in $(VERSIONS); do $(MAKE) -s -C $$v || exit 1; echo "built $$v/server and $$v/client"; done

test: all
	tests/test_v1.sh
	tests/test_v2.sh
	tests/test_v3.sh

clean:
	@for v in $(VERSIONS); do $(MAKE) -s -C $$v clean; done

.PHONY: all test clean
