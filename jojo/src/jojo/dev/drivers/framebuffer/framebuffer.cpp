#include "framebuffer.hpp"

namespace {
	bool inside(const Framebuffer& framebuffer, int x, int y) {
		return framebuffer.address != nullptr && x >= 0 && y >= 0 &&
			x < static_cast<int>(framebuffer.width) && y < static_cast<int>(framebuffer.height);
	}
}

void Framebuffer::put_pixel(int x, int y, uint32_t color) {
	if (!inside(*this, x, y)) return;
	const uint32_t stride = pitch == 0 ? width : pitch / sizeof(uint32_t);
	address[static_cast<size_t>(y) * stride + static_cast<size_t>(x)] = color;
}

void Framebuffer::fill_rect(int x, int y, int rectWidth, int rectHeight, uint32_t color) {
	if (rectWidth <= 0 || rectHeight <= 0) return;
	for (int row = 0; row < rectHeight; ++row) {
		for (int column = 0; column < rectWidth; ++column) put_pixel(x + column, y + row, color);
	}
}

void Framebuffer::draw_rect(int x, int y, int rectWidth, int rectHeight, uint32_t color) {
	if (rectWidth <= 0 || rectHeight <= 0) return;
	for (int column = 0; column < rectWidth; ++column) {
		put_pixel(x + column, y, color);
		put_pixel(x + column, y + rectHeight - 1, color);
	}
	for (int row = 0; row < rectHeight; ++row) {
		put_pixel(x, y + row, color);
		put_pixel(x + rectWidth - 1, y + row, color);
	}
}
