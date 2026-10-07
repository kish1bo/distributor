#include <cstdint>
#include <cstddef>

struct Framebuffer {

    uint32_t* address;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    
    void put_pixel(int x, int y, uint32_t color);
    void fill_rect(int x, int y, int width, int height, uint32_t color);
    void draw_rect(int x, int y, int width, int height, uint32_t color);
};