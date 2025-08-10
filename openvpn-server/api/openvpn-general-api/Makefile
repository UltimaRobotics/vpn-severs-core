
CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2
TARGET = openvpn-manager
SOURCES = main.cpp openvpn_manager.cpp
OBJECTS = $(SOURCES:.cpp=.o)

.PHONY: all clean install uninstall

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(TARGET)

install: $(TARGET)
	sudo cp $(TARGET) /usr/local/bin/
	sudo chmod +x /usr/local/bin/$(TARGET)
	@echo "OpenVPN Manager installed to /usr/local/bin/$(TARGET)"
	@echo "Run with: sudo $(TARGET) <command>"

uninstall:
	sudo rm -f /usr/local/bin/$(TARGET)
	@echo "OpenVPN Manager uninstalled"

# Development targets
debug: CXXFLAGS += -g -DDEBUG
debug: $(TARGET)

test: $(TARGET)
	@echo "Testing OpenVPN Manager..."
	./$(TARGET) help

# Create sample configuration files
samples:
	@echo "Creating sample configuration files..."
	@mkdir -p examples
	@echo "SERVER_ID=server1" > examples/server1.conf
	@echo "SERVER_IP=192.168.1.100" >> examples/server1.conf
	@echo "SERVER_PORT=1194" >> examples/server1.conf
	@echo "CLIENT_NET=10.8.1.0/24" >> examples/server1.conf
	@echo "DNS_SERVER1=8.8.8.8" >> examples/server1.conf
	@echo "DNS_SERVER2=8.8.4.4" >> examples/server1.conf
	@echo "PROTOCOL=udp" >> examples/server1.conf
	@echo "Sample configuration created: examples/server1.conf"

help:
	@echo "Available targets:"
	@echo "  all      - Build the OpenVPN Manager"
	@echo "  clean    - Remove build artifacts"
	@echo "  install  - Install to /usr/local/bin (requires sudo)"
	@echo "  uninstall- Remove from /usr/local/bin (requires sudo)"
	@echo "  debug    - Build with debug symbols"
	@echo "  test     - Run basic tests"
	@echo "  samples  - Create sample configuration files"
	@echo "  help     - Show this help message"
