#ifndef SCHEME_HPP
#define SCHEME_HPP

#include <s7.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

struct Scheme;

namespace scheme_detail {

template<typename>
struct dependent_false: std::false_type {};

// Detects `static std::optional<T> T::from_scheme(Scheme&, s7_pointer)`.
template<typename T, typename = void>
struct has_from_scheme: std::false_type {};

template<typename T>
struct has_from_scheme<
    T,
    std::enable_if_t<std::is_same_v<
        decltype(T::from_scheme(std::declval<Scheme&>(), std::declval<s7_pointer>())),
        std::optional<T>>>>: std::true_type {};

// Detects `s7_pointer T::into_scheme(Scheme&)`.
template<typename T, typename = void>
struct has_into_scheme: std::false_type {};

template<typename T>
struct has_into_scheme<
    T,
    std::enable_if_t<std::is_same_v<
        decltype(std::declval<T&>().into_scheme(std::declval<Scheme&>())),
        s7_pointer>>>: std::true_type {};

// Human-readable name for type errors raised back into Scheme.
template<typename T>
const char* type_description() {
    if constexpr (std::is_same_v<bool, T>) {
        return "a boolean";
    } else if constexpr (std::is_integral_v<T>) {
        return "an integer";
    } else if constexpr (std::is_floating_point_v<T>) {
        return "a real";
    } else if constexpr (std::is_same_v<const char*, T>
                         || std::is_same_v<std::string, T>) {
        return "a string";
    } else {
        return typeid(T).name();
    }
}

} // namespace scheme_detail

struct Scheme {

    Scheme(): scheme(nullptr) {}
    Scheme(s7_scheme* scheme_): scheme(scheme_) {}

    s7_scheme* raw() const { return scheme; }

    void load(const char* file);

    s7_pointer eval(const char* code);

    template<typename T>
    std::optional<T> eval(const char* code);

    template<typename... Vals>
    void define_constant(std::tuple<const char*, Vals, const char*>&& ... vals);

    template<auto P>
    void define_function(const char* name, const char* doc = "");

    template<typename Ret, typename... Args>
    decltype(auto) apply(const char* func, Args... args);

    template<typename T>
    std::optional<T> from(s7_pointer);

    template<typename T>
    s7_pointer into(T);

    template<typename CAR>
    s7_pointer cons(CAR car, s7_pointer cdr);

    s7_pointer list();

    template<typename CAR, typename... Rest>
    s7_pointer list(CAR car, Rest... rest);

    template<typename T>
    s7_pointer list(const std::vector<T>& vec);

    template<typename... TY>
    std::tuple<std::optional<TY>...> to_tuple(s7_pointer list);

  private:

    template<typename... TY, size_t... I>
    auto to_tuple_impl([[maybe_unused]] s7_pointer cons, std::index_sequence<I...>) {
        return std::make_tuple(from<TY>(s7_list_ref(scheme, cons, I))...);
    }

    s7_scheme* scheme;
};

namespace scheme_detail {

template<typename Ret, typename... Args, typename Fn, std::size_t... I,
         typename... Prefix>
s7_pointer invoke_with_args(Scheme& scheme, s7_pointer args, Fn&& f,
                            std::index_sequence<I...>, Prefix... prefix) {
    auto converted = scheme.to_tuple<Args...>(args);
    s7_pointer bad_arg = nullptr;
    s7_int bad_pos = 0;
    const char* expected = nullptr;
    [[maybe_unused]] auto check = [&](bool ok, std::size_t pos,
                                      const char* descr) {
        if (!ok && bad_arg == nullptr) {
            bad_arg = s7_list_ref(scheme.raw(), args, pos);
            bad_pos = static_cast<s7_int>(pos) + 1;
            expected = descr;
        }
    };
    (check(std::get<I>(converted).has_value(), I,
           type_description<Args>()), ...);
    if (bad_arg != nullptr) {
        return s7_wrong_type_arg_error(scheme.raw(), "c++ function", bad_pos,
                                       bad_arg, expected);
    }
    if constexpr (std::is_void_v<Ret>) {
        f(prefix..., *std::get<I>(converted)...);
        return s7_unspecified(scheme.raw());
    } else {
        return scheme.into(f(prefix..., *std::get<I>(converted)...));
    }
}

} // namespace scheme_detail

template<auto, typename>
struct scheme_function_generator_helper {};

template<auto F, typename Ret, typename... Args>
struct scheme_function_generator_helper<F, Ret(Args...)> {
    static s7_pointer call(s7_scheme*, s7_pointer);
    constexpr static size_t arg_count = sizeof...(Args);
};

template<auto F, typename Ret, typename... Args>
struct scheme_function_generator_helper<F, Ret(Scheme*, Args...)> {
    static s7_pointer call(s7_scheme*, s7_pointer);
    constexpr static size_t arg_count = sizeof...(Args);
};

template<auto F, typename Ret, typename... Args>
inline s7_pointer scheme_function_generator_helper<F, Ret(Args...)>::call(
    s7_scheme* scheme_,
    s7_pointer args) {
    Scheme scheme(scheme_);
    return scheme_detail::invoke_with_args<Ret, std::decay_t<Args>...>(
        scheme, args, F, std::index_sequence_for<Args...>());
}

template<auto F, typename Ret, typename... Args>
inline s7_pointer scheme_function_generator_helper<F,
                                                   Ret(Scheme*, Args...)>::call(
    s7_scheme* scheme_,
    s7_pointer args) {
    Scheme scheme(scheme_);
    return scheme_detail::invoke_with_args<Ret, std::decay_t<Args>...>(
        scheme, args, F, std::index_sequence_for<Args...>(), &scheme);
}


template<auto F, typename Ret, typename... Args, typename C>
struct scheme_function_generator_helper<F, Ret (C::*)(Args...)> {
    static s7_pointer call(s7_scheme*, s7_pointer);
    static Ret inner(C* this_, Args... args) {
        return (this_->*F)(args...);
    }
    constexpr static size_t arg_count = sizeof...(Args) + 1;
};

template<auto F, typename Ret, typename... Args, typename C>
struct scheme_function_generator_helper<F, Ret (C::*)(Scheme*, Args...)> {
    static s7_pointer call(s7_scheme*, s7_pointer);
    static Ret inner(Scheme* scheme, C* this_, Args... args) {
        return (this_->*F)(scheme,
                           args...);
    }
    constexpr static size_t arg_count = sizeof...(Args) + 1;
};

template<auto F, typename Ret, typename... Args, typename C>
inline s7_pointer scheme_function_generator_helper<F, Ret (C::*)(Scheme*,
                                                                 Args...)>::call(
    s7_scheme* scheme_,
    s7_pointer args) {
    return scheme_function_generator_helper<scheme_function_generator_helper<F,
                                                                             Ret (C::*)(
                                                                                 Scheme*,
                                                                                 Args...)>::inner,
                                            Ret(Scheme*,
                                                C*,
                                                Args...)>
           ::call(
        scheme_,
        args);
}

template<auto F, typename Ret, typename... Args, typename C>
inline s7_pointer scheme_function_generator_helper<F,
                                                   Ret (C::*)(Args...)>::call(
    s7_scheme* scheme_,
    s7_pointer args) {
    return scheme_function_generator_helper<scheme_function_generator_helper<F,
                                                                             Ret (C::*)(
                                                                                 Args...)>::inner,
                                            Ret(C*, Args...)>::call(scheme_,
                                                                    args);
}

template<auto F, typename T = decltype(F)>
struct scheme_function_generator: scheme_function_generator_helper<F,
                                                                   std::remove_pointer_t<std::remove_cv_t<T>>>
{};


/* Inline definitions */

inline void Scheme::load(const char* file) {
    s7_load(scheme, file);
}

inline s7_pointer Scheme::eval(const char* code) {
    return s7_eval_c_string(scheme, code);
}

template<typename T>
inline std::optional<T> Scheme::eval(const char* code) {
    return from<T>(eval(code));
}

template<auto P>
inline void Scheme::define_function(const char* name, const char* doc) {
    s7_define_function(scheme,
                       name,
                       scheme_function_generator<P>::call,
                       scheme_function_generator<P>::arg_count,
                       0,
                       false,
                       doc);
}

template<typename... Vals>
inline void Scheme::define_constant(std::tuple<const char*, Vals,
                                               const char*>&& ... vals) {
    auto conv = [this](auto&& val) { return into(std::get<1>(val)); };
    std::array<const char*, sizeof...(Vals)> names = {std::get<0>(vals)...};
    std::array<s7_pointer, sizeof...(Vals)> stuff = {conv(vals)...};
    std::array<const char*, sizeof...(Vals)> docs = {std::get<2>(vals)...};
    for (size_t i = 0; i < sizeof...(Vals); ++i) {
        s7_define_constant_with_documentation(scheme,
                                              names[i],
                                              stuff[i],
                                              docs[i]);
    }
}

template<typename Ret, typename... Args>
inline decltype(auto) Scheme::apply(const char* func, Args... args) {
    if constexpr (std::is_void_v<Ret>) {
        s7_call(scheme,
                s7_name_to_value(scheme, func),
                list(args...));
    } else {
        return from<Ret>(s7_call(scheme,
                                 s7_name_to_value(scheme, func),
                                 list(args...)));
    }
}

template<typename CAR>
inline s7_pointer Scheme::cons(CAR car, s7_pointer cdr) {
    return s7_cons(scheme, into(car), cdr);
}

inline s7_pointer Scheme::list() {
    return s7_nil(scheme);
}

template<typename CAR, typename... Rest>
inline s7_pointer Scheme::list(CAR car, Rest... rest) {
    return cons(car, list(rest...));
}

template<typename T>
inline std::optional<T> Scheme::from(s7_pointer val) {
    if constexpr (std::is_same_v<s7_pointer, T>) {
        return std::optional<s7_pointer>(val);
    } else if constexpr (std::is_same_v<bool, T>) {
        return (s7_is_boolean(val))
               ? std::optional<bool>(s7_boolean(scheme, val))
               : std::optional<bool>();
    } else if constexpr (std::is_integral_v<T>) {
        return (s7_is_integer(val))
               ? std::optional<T>(static_cast<T>(s7_integer(val)))
               : std::optional<T>();
    } else if constexpr (std::is_floating_point_v<T>) {
        // s7_is_real accepts integers and rationals too; s7_number_to_real
        // handles all of them (s7_real alone would misread an integer).
        return (s7_is_real(val))
               ? std::optional<T>(static_cast<T>(s7_number_to_real(scheme, val)))
               : std::optional<T>();
    } else if constexpr (std::is_same_v<const char*, T>) {
        return (s7_is_string(val))
            ? std::optional<T>(s7_string(val))
            : std::optional<T>();
    } else if constexpr (std::is_same_v<std::string, T>) {
        return (s7_is_string(val))
            ? std::optional<T>(std::string(
                  s7_string(val),
                  static_cast<std::size_t>(s7_string_length(val))))
            : std::optional<T>();
    } else if constexpr (std::is_pointer_v<T>) {
        return (s7_is_c_pointer_of_type(
                    val,
                    s7_make_symbol(
                        scheme,
                        typeid(std::remove_pointer_t<T>).name())))
               ? std::optional<T>(static_cast<T>(s7_c_pointer(val)))
               : std::optional<T>();
    } else if constexpr (scheme_detail::has_from_scheme<T>::value) {
        return T::from_scheme(*this, val);
    } else {
        static_assert(scheme_detail::dependent_false<T>::value,
                      "Unsupported conversion from Scheme type");
    }
}

template<typename T>
inline s7_pointer Scheme::into(T val) {
    if constexpr (std::is_same_v<s7_pointer, T>) {
        return val;
    } else if constexpr (std::is_integral_v<T>) {
        if constexpr (std::is_same_v<bool, T>) {
            return s7_make_boolean(scheme, val);
        } else {
            return s7_make_integer(scheme, val);
        }
    } else if constexpr (std::is_enum_v<T>) {
        return s7_make_integer(scheme, static_cast<int>(val));
    } else if constexpr (std::is_floating_point_v<T>) {
        return s7_make_real(scheme, val);
    } else if constexpr (std::is_same_v<const char*, T>
                         || std::is_same_v<char*, T>) {
        return s7_make_string(scheme, val);
    } else if constexpr (std::is_same_v<std::string, T>) {
        return s7_make_string_with_length(scheme, val.data(),
                                          static_cast<s7_int>(val.size()));
    } else if constexpr (std::is_pointer_v<T>) {
        return s7_make_c_pointer_with_type(
            scheme,
            static_cast<void*>(val),
            s7_make_symbol(scheme,
                           typeid(std::remove_pointer_t<T>).name()),
            s7_f(scheme));
    } else if constexpr (scheme_detail::has_into_scheme<T>::value) {
        return val.into_scheme(*this);
    } else {
        static_assert(scheme_detail::dependent_false<T>::value,
                      "Unsupported conversion into Scheme type");
    }
}


template<typename T>
s7_pointer Scheme::list(const std::vector<T>& vec) {
    s7_pointer prev = s7_nil(scheme);
    auto begin = vec.rbegin();
    auto end = vec.rend();
    for (; begin != end; ++begin) {
        prev = cons(*begin, prev);
    }
    return prev;
}

template<typename... TY>
inline std::tuple<std::optional<TY>...> Scheme::to_tuple(s7_pointer list) {
    return to_tuple_impl<TY...>(
        list,
        std::make_index_sequence<sizeof...(TY)>());
}

#endif // ifndef SCHEME_HPP
