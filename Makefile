CXX = g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -pthread

TARGET = rw
SRCS = rw.cpp MonitorRW.cpp ControlAtomicoRW.cpp Verificador.cpp
OBJS = $(SRCS:.cpp=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean