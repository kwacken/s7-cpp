#include "scheme.hpp"

#include <cstdio>
#include <string>

int add(int a, int b) { return a + b; }

std::string greet(std::string name) { return "hello, " + name; }

int main() {
    s7_scheme* sc = s7_init();
    Scheme scheme(sc);

    scheme.define_function<add>("add", "(add a b) adds two integers");
    scheme.define_function<greet>("greet", "(greet name) returns a greeting");

    scheme.eval("(define (square x) (* x x))");

    std::printf("(add 2 3)        => %d\n", *scheme.eval<int>("(add 2 3)"));
    std::printf("(greet \"s7\")     => %s\n",
                scheme.eval<std::string>("(greet \"s7\")")->c_str());
    std::printf("square(7) from C++ => %d\n", *scheme.apply<int>("square", 7));

    return 0;
}
