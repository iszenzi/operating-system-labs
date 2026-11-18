#ifndef LAB05_CONTRACTS_H
#define LAB05_CONTRACTS_H

#ifdef _WIN32
#ifdef LAB05_LIBRARY
#define LAB05_API __declspec(dllexport)
#else
#define LAB05_API __declspec(dllimport)
#endif
#else
#define LAB05_API
#endif

LAB05_API float SinIntegral(float A, float B, float e);
LAB05_API char *translation(long x);

typedef float (*IntegralFunction)(float, float, float);
typedef char *(*TranslationFunction)(long);

#endif
