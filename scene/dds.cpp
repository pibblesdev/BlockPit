// Turns raw 8-bit RGBA pixels into the PS5's picture format (BC7 DDS) with AnyDevKit's encoder: dds <width> <height> <out.dds> < pixels. See dds.sh.
#include "Writer/DdsWriter.hpp"
#include <cstdio>
#include <cstdlib>
int main(int count, char** arg)
{
	if (count != 4) return 2;
	AnyDevKit::RgbaImage image; image.Width = std::atoi(arg[1]); image.Height = std::atoi(arg[2]); image.Pixels.resize(std::size_t(image.Width) * image.Height * 4);
	if (std::fread(image.Pixels.data(), 1, image.Pixels.size(), stdin) != image.Pixels.size()) return 3;
	const auto out = AnyDevKit::Icon::DdsWriter::Build(image); std::FILE* f = std::fopen(arg[3], "wb");
	return !f || std::fwrite(out.data(), 1, out.size(), f) != out.size() || std::fclose(f);
}
