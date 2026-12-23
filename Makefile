# make test    checks the lock rules and runs the compiled clock in a simulator
# make build   compiles both programs
CLI ?= arduino-cli

test: build/lock_test build/clock/digital-clock.ino.hex tests/node_modules
	./build/lock_test
	cd tests && npm test --silent

build: build/clock/digital-clock.ino.hex
	$(CLI) compile -b esp32:esp32:esp32 --warnings default --output-dir build/lock passcode-lock

build/lock_test: tests/lock_test.cpp passcode-lock/lock.h
	mkdir -p build
	g++ -std=c++17 -Wall -Wextra -Werror tests/lock_test.cpp -o $@

build/clock/digital-clock.ino.hex: digital-clock/digital-clock.ino
	$(CLI) compile -b arduino:avr:uno --warnings default --output-dir build/clock digital-clock

tests/node_modules: tests/package-lock.json
	cd tests && npm ci

.PHONY: test build
