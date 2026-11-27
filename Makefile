erlhub: main.cpp errors.hpp inventory.hpp logistics.hpp archive.hpp
	g++ -std=c++17 -Wall -Wextra -o erlhub main.cpp

clean:
	rm -f erlhub *.bin *.tmp
