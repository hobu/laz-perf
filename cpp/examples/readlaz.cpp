// readlaz.cpp
// Read a LAZ file
//

#include "readers.hpp"

#include <iostream>
#include <string.h>
#include <string>
#include <vector>
#ifdef EMSCRIPTEN_BUILD
	#include <emscripten.h>
#endif

int main(int argc, char *argv[]) {
	if (argc < 2) {
		std::cerr << "Usage: readlaz <file.laz>" << std::endl;
		return -1;
	}

	std::string filename = argv[1];

#ifdef EMSCRIPTEN_BUILD
	EM_ASM(
			FS.mkdir('/files');
			FS.mount(NODEFS, { root: '.' }, '/files');
	);

	filename = std::string("/files/" + filename);

	std::ifstream file(filename, std::ios::binary);
	if (!file.good()) {
		std::cerr << "Could not open file for reading: " << filename << std::endl;
		std::cerr << strerror(errno) << std::endl;
		return -1;
	}
#else
	std::ifstream file(filename, std::ios::binary);
	if (!file.good()) {
		std::cerr << "Could not open file for reading: " << filename << std::endl;
		std::cerr << strerror(errno) << std::endl;
		return -1;
	}
#endif


	lazperf::reader::generic_file f(file);

	size_t count = f.pointCount();
	// The point size comes from the file, so a fixed-size buffer isn't safe.
	std::vector<char> buf(f.header().point_record_length);

	for(size_t i = 0 ; i < count ; i ++)
		f.readPoint(buf.data()); // read the point out

	return 0;
}
