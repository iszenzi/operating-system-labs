#include "contracts.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>

float SinIntegral(float A, float B, float e)
{
    if (!isfinite(A) || !isfinite(B) || !isfinite(e) || e <= 0.0f)
    {
        return NAN;
    }

    double left = A;
    double right = B;
    double sign = 1.0;
    if (left > right)
    {
        left = B;
        right = A;
        sign = -1.0;
    }
    if ((right - left) / e > 10000000.0)
    {
        return NAN;
    }

    double total = 0.0;
    while (left < right)
    {
        double next = left + e;
        if (next <= left)
        {
            return NAN;
        }
        if (next > right)
        {
            next = right;
        }
#if IMPLEMENTATION == 1
        total += (next - left) * sin(left);
#else
        total += (next - left) * (sin(left) + sin(next)) / 2.0;
#endif
        left = next;
    }
    total *= sign;
    if (fabs(total) > FLT_MAX)
    {
        return NAN;
    }
    return (float)total;
}

char *translation(long x)
{
#if IMPLEMENTATION == 1
    const unsigned long base = 2;
#else
    const unsigned long base = 3;
#endif
    char *result = malloc(sizeof(unsigned long) * CHAR_BIT + 2);
    if (result == NULL)
    {
        return NULL;
    }

    size_t start = 0;
    unsigned long number = (unsigned long)x;
    if (x < 0)
    {
        result[start++] = '-';
        number = 0UL - number;
    }
    size_t length = start;
    do
    {
        result[length++] = (char)('0' + number % base);
        number /= base;
    } while (number != 0);

    result[length] = '\0';
    for (size_t left = start, right = length - 1; left < right; ++left, --right)
    {
        char digit = result[left];
        result[left] = result[right];
        result[right] = digit;
    }
    return result;
}
