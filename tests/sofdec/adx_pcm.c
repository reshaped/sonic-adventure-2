/* A maximum scale overflows signed Q16 before the predictor contributes
 * anything. Check both nibbles of every byte and the two samples each
 * decoder carries into the next call. */
#include <assert.h>
#include <string.h>
#include <adx_dcd3.h>

static Sint16 clipped(int code)
{
    int sample = (code < 8 ? code : code - 16) * 8192;
    if (sample > 32767) {
        return 32767;
    }
    if (sample < -32768) {
        return -32768;
    }
    return (Sint16)sample;
}

static void check(const Sint16 *samples, const Sint16 *history, int byte)
{
    int i;
    for (i = 0; i < 32; i += 2) {
        assert(samples[i] == clipped(byte >> 4));
        assert(samples[i + 1] == clipped(byte & 15));
    }
    assert(history[0] == samples[31]);
    assert(history[1] == samples[30]);
}

int main(void)
{
    Sint8 input[36] = {0};
    Sint16 left[32], right[32], mono[32];
    Sint16 l[2] = {0}, r[2] = {0}, m[2] = {0};
    int code;
    input[0] = input[18] = 0x1f;
    input[1] = input[19] = (Sint8)0xff;
    for (code = 0; code < 256; code++) {
        memset(input + 2, code, 16);
        memset(input + 20, 255 - code, 16);
        assert(ADX_DecodeMonoFloat(input, 1, mono, m, 0, 0) == 1);
        assert(ADX_DecodeSteFloat(input, 2, left, l, right, r, 0, 0) == 2);
        check(mono, m, code);
        check(left, l, code);
        check(right, r, 255 - code);
    }

    /* 57344 clips at the output. Half of it still predicts 28672. */
    memset(input + 2, 0, 16);
    input[2] = 0x70;
    m[0] = m[1] = 0;
    assert(ADX_DecodeMonoFloat(input, 1, mono, m, 2048, 0) == 1);
    assert(mono[0] == 32767 && mono[1] == 28672);
    return 0;
}
