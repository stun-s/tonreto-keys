// The host's math for the engine built natively. A browser gives its own.
#include <math.h>
double host_sin(double x) { return sin(x); }
double host_exp2(double x) { return exp2(x); }
double host_log2(double x) { return log2(x); }
