kernel void add(global const uchar * source, global uchar * target, int count, uchar number)
{
    const int i = get_global_id(0);
    if (i < count)
        target[i] = source[i] + number;
}

kernel void addToEach(global int * numbers, int number)
{
    numbers[get_global_id(0)] += number;
}

constant sampler_t EXACT = CLK_NORMALIZED_COORDS_FALSE | CLK_ADDRESS_CLAMP_TO_EDGE | CLK_FILTER_NEAREST;

kernel void swapSides(read_only image2d_t source, write_only image2d_t target)
{
    const int2 place = {get_global_id(0), get_global_id(1)};
    const int width = get_image_width(source);
    if (place.x < width && place.y < get_image_height(source))
        write_imagef(target, place, read_imagef(source, EXACT, (int2)(width - 1 - place.x, place.y)));
}
