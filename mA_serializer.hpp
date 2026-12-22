/*******************************************************************************
 * Copyright (c) 2026 Tim Wensky
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 ******************************************************************************/

/*******************
 * FILE DESCRIPTION
 *******************************************************************************
 *
 * microPlasma add-on: mA::serializer
 *
 ******************************************************************************/
#ifndef __mA_serializer_HPP__
#define __mA_serializer_HPP__

/**
 * include files
 *******************************************************************************
 */
#include <cstdint>
#include <cstring>
#include <string>
#include <array>
#include <vector>
#include <type_traits>
#include <iterator>
#include <utility>
#include "microPlasma.hpp"
#include "mA_ptr.hpp"
#include "mA_stream.hpp"

/**
 * namespace
 *******************************************************************************
 */
namespace microPlasma
{
namespace mA
{
/**
 * global types
 *******************************************************************************
 */

/**
 * global constants
 *******************************************************************************
 */

/**
 * global macros
 *******************************************************************************
 */

/*
 * the second way to make a class serializable: its members say themselves that
 * they are stored. the class derives from mA::serializable and writes neither
 * serialize() nor deserialize():
 *
 *   class settings_t: public mA::serializable
 *   {
 *       mA_SERIALIZABLE_BEGIN()
 *
 *       public:
 *           mA_SERIALIZABLE(          uint32_t,    interval ) = 100;
 *           mA_SERIALIZABLE(          std::string, name );
 *           mA_SERIALIZABLE_SINCE( 2, int32_t,     threshold ) = 50;     // added in version 2
 *
 *       mA_SERIALIZABLE_END
 *       mA_SERIALIZABLE_VERSION( 2 )
 *   };
 *
 *   s << settings;                  // the version 2, then interval, name and threshold
 *   s >> settings;                  // a record of version 1 leaves threshold as it was
 *
 * the bytes are those of a class whose serialize() writes the version as an
 * uint32_t - only if the class or a base has mA_SERIALIZABLE_VERSION - and then
 * the members in the order of their declaration, the members of its base
 * first. nothing else: no type tag, no length of the record.
 *
 *   mA_SERIALIZABLE_BEGIN()               before the first stored member
 *   mA_SERIALIZABLE_BEGIN( base )         the same in a derived class, naming its base
 *   mA_SERIALIZABLE( T, name )            one member per line, between the markers.
 *                                         an initial value follows the macro
 *   mA_SERIALIZABLE_SINCE( V, T, name )   a member added in version V: an older
 *                                         record leaves it as it is
 *   mA_SERIALIZABLE_END                   behind the last stored member
 *   mA_SERIALIZABLE_VERSION( n )          anywhere in the class with the markers; a
 *                                         name as n is declared before it. one
 *                                         count for a base and every class
 *                                         derived from it
 *
 * the macros leave the access as it is. a member between the markers without
 * the macro is not stored, nor is one outside them. a type with a comma needs a
 * using name. a member dropped or changed: convertVersion() of its class reads
 * the older versions. all names beginning with _mA_ are taken in such a class
 */

/*
 * the begin marker, on a line of its own before the first stored member.
 * without an argument when no base has markers; otherwise it names the base -
 * the next one with markers, or a class without markers between the two - and
 * the members of the base are written and read before the own ones. it leaves
 * the access as it is, declares names beginning with _mA_ and makes
 * mA::serializable a friend.
 */
#define mA_SERIALIZABLE_BEGIN( ... )                                                                                    \
    using _mA_base = ::microPlasma::mA::serial::base_t<__VA_ARGS__>;                                                    \
    static constexpr ::std::uint32_t _mA_begin = __LINE__;                                                              \
                                                                                                                        \
    template<::std::uint32_t _mA_L>                                                                                     \
    ::microPlasma::mA::serial::none_t _mA_at( ::microPlasma::mA::serial::line_t<_mA_L> ) const;                         \
                                                                                                                        \
    void _mA_begins() const;                                                                                            \
                                                                                                                        \
    friend class ::microPlasma::mA::serializable;

/*
 * declares the member T name and marks it stored: written and read with the
 * static type T, in the order of the lines, between the markers of its class.
 * one per line; an initial value or attributes follow the macro, before the ;.
 * the access is the one in force. T with a comma needs a using name; const,
 * references and bitfields do not compile, nor an array of char, of pointers,
 * of a single byte or of elements that are not trivially copyable.
 */
#define mA_SERIALIZABLE( T, name )                                                                                      \
    mA_SERIALIZABLE_MEMBER( 0, T, name )

/*
 * as mA_SERIALIZABLE( T, name ), for a member added in version V: at least 1,
 * at most the version of the class. it is always written, and read only from
 * a record of version V or newer - an older one leaves it as it is, unless
 * convertVersion() of its class reads it.
 */
#define mA_SERIALIZABLE_SINCE( V, T, name )                                                                             \
    static_assert( ( V ) >= 1, "mA_SERIALIZABLE_SINCE: the version must be 1 or more" );                                \
    mA_SERIALIZABLE_MEMBER( V, T, name )

/*
 * the common part of the two above, not meant to be used by itself. the access
 * function is never called: its type tells where the member lies, and since
 * which version it is there
 */
#define mA_SERIALIZABLE_MEMBER( V, T, name )                                                                            \
    auto _mA_at( ::microPlasma::mA::serial::line_t<__LINE__> ) const                                                    \
    {                                                                                                                   \
        using _mA_self = ::std::remove_cv_t<::std::remove_reference_t<decltype( *this )>>;                              \
        using _mA_type = decltype( _mA_self::name );                                                                    \
                                                                                                                        \
        static_assert( ::microPlasma::mA::serializable::_mA_hasBegin<_mA_self>(),                                       \
                       "mA_SERIALIZABLE: the class has no mA_SERIALIZABLE_BEGIN of its own" );                          \
        static_assert( ::microPlasma::mA::serializable::_mA_hasEnd<_mA_self>(),                                         \
                       "mA_SERIALIZABLE: the class has no mA_SERIALIZABLE_END of its own" );                            \
        static_assert( ::microPlasma::mA::serializable::_mA_inside<_mA_self>( __LINE__ ),                               \
                       "mA_SERIALIZABLE: the member lies outside the markers of its class" );                           \
        static_assert( !::std::is_const<_mA_type>::value,                                                               \
                       "mA_SERIALIZABLE: a const member cannot be read" );                                              \
        static_assert( ::microPlasma::mA::serial::arrayOk<_mA_type>(),                                                  \
                       "mA_SERIALIZABLE: an array only of trivially copyable elements, no pointers, no char, "          \
                       "more than one byte - else std::array or std::string" );                                         \
        static_assert( ::microPlasma::mA::serial::volatileOk<_mA_type>(),                                               \
                       "mA_SERIALIZABLE: volatile only for a trivially copyable type" );                                \
        static_assert( ::microPlasma::mA::serializable::_mA_since<_mA_self, ( V )>(),                                   \
                       "mA_SERIALIZABLE_SINCE: newer than the version of the class, or the class has none" );           \
                                                                                                                        \
        return( ::microPlasma::mA::serial::member_t<decltype( &_mA_self::name ), &_mA_self::name, ( V )>{} );           \
    }                                                                                                                   \
                                                                                                                        \
    ::microPlasma::mA::serial::type_t<T> name

/*
 * the end marker, behind the last stored member. it declares the functions
 * that write and read the members between the markers - those of the base
 * first, through the functions of the base - and checks the markers, the base
 * and the derivation from mA::serializable: once, publicly and not virtually.
 * a class with a begin marker needs it: without it << and >> of the class do
 * not compile, nor the end marker of a class that names it as its base. a
 * class template written through a reference to its base goes unnoticed and
 * stores only the members of that base.
 */
#define mA_SERIALIZABLE_END                                                                                             \
    static constexpr ::std::uint32_t _mA_end = __LINE__;                                                                \
                                                                                                                        \
    template<::std::uint32_t _mA_L, ::std::uint32_t _mA_N>                                                              \
    mP_INLINE void _mA_writeLines( [[maybe_unused]] ::microPlasma::mA::ISerializer& _mA_s ) const                       \
    {                                                                                                                   \
                                                                                                                        \
        if constexpr( _mA_N == 1 )                                                                                      \
        {                                                                                                               \
            using _mA_m = decltype( _mA_at( ::microPlasma::mA::serial::line_t<_mA_L>{} ) );                             \
                                                                                                                        \
            if constexpr( _mA_m::member )                                                                               \
            {                                                                                                           \
                _mA_s << ( this->*_mA_m::pointer );                                                                     \
            }                                                                                                           \
                                                                                                                        \
        }                                                                                                               \
        else if constexpr( _mA_N > 1 )                                                                                  \
        {                                                                                                               \
            _mA_writeLines<_mA_L, _mA_N / 2>( _mA_s );                                                                  \
            _mA_writeLines<_mA_L + _mA_N / 2, _mA_N - _mA_N / 2>( _mA_s );                                              \
        }                                                                                                               \
                                                                                                                        \
    }                                                                                                                   \
                                                                                                                        \
    template<::std::uint32_t _mA_L, ::std::uint32_t _mA_N>                                                              \
    mP_INLINE void _mA_readLines( [[maybe_unused]] ::microPlasma::mA::ISerializer& _mA_s,                               \
                                  [[maybe_unused]] ::std::uint32_t _mA_v )                                              \
    {                                                                                                                   \
                                                                                                                        \
        if constexpr( _mA_N == 1 )                                                                                      \
        {                                                                                                               \
            using _mA_m = decltype( _mA_at( ::microPlasma::mA::serial::line_t<_mA_L>{} ) );                             \
                                                                                                                        \
            if constexpr( _mA_m::member && ( _mA_m::since == 0 ) )                                                      \
            {                                                                                                           \
                _mA_s >> ( this->*_mA_m::pointer );                                                                     \
            }                                                                                                           \
            else if constexpr( _mA_m::member )                                                                          \
            {                                                                                                           \
                                                                                                                        \
                if( _mA_v >= _mA_m::since )                                                                             \
                {                                                                                                       \
                    _mA_s >> ( this->*_mA_m::pointer );                                                                 \
                }                                                                                                       \
                                                                                                                        \
            }                                                                                                           \
                                                                                                                        \
        }                                                                                                               \
        else if constexpr( _mA_N > 1 )                                                                                  \
        {                                                                                                               \
            _mA_readLines<_mA_L, _mA_N / 2>( _mA_s, _mA_v );                                                            \
            _mA_readLines<_mA_L + _mA_N / 2, _mA_N - _mA_N / 2>( _mA_s, _mA_v );                                        \
        }                                                                                                               \
                                                                                                                        \
    }                                                                                                                   \
                                                                                                                        \
    auto _mA_write( ::microPlasma::mA::ISerializer& _mA_s ) const                                                       \
        -> ::microPlasma::mA::serial::level_t<::std::remove_cv_t<::std::remove_pointer_t<decltype( this )>>,            \
                                              ::microPlasma::mA::serializable::_mA_level_t<_mA_base>> * override        \
    {                                                                                                                   \
        using _mA_self = ::std::remove_cv_t<::std::remove_pointer_t<decltype( this )>>;                                 \
                                                                                                                        \
        static_assert( ::microPlasma::mA::serializable::_mA_hasBegin<_mA_self>(),                                       \
                       "mA_SERIALIZABLE_END: the class has no mA_SERIALIZABLE_BEGIN of its own" );                      \
        static_assert( ::microPlasma::mA::serializable::_mA_ordered<_mA_self>(),                                        \
                       "mA_SERIALIZABLE_END: it must stand behind mA_SERIALIZABLE_BEGIN" );                             \
        static_assert( ::microPlasma::mA::serializable::_mA_single<_mA_self>(),                                         \
                       "mA_SERIALIZABLE: the class must derive from mA::serializable once, "                            \
                       "publicly and not virtually" );                                                                  \
        static_assert( ::microPlasma::mA::serial::closed<_mA_base>(),                                                   \
                       "mA_SERIALIZABLE_BEGIN( base ): the base has no mA_SERIALIZABLE_END "                            \
                       "behind its begin marker" );                                                                     \
                                                                                                                        \
        ::microPlasma::mA::serializable::_mA_writeOf<_mA_base>( *this, _mA_s );                                         \
        _mA_writeLines<_mA_begin + 1, ::microPlasma::mA::serializable::_mA_lines<_mA_self>()>( _mA_s );                 \
                                                                                                                        \
        return( nullptr );                                                                                              \
    }                                                                                                                   \
                                                                                                                        \
    void _mA_read( ::microPlasma::mA::ISerializer& _mA_s, ::std::uint32_t _mA_v ) override                              \
    {                                                                                                                   \
        ::microPlasma::mA::serializable::_mA_readOf<_mA_base>( *this, _mA_s, _mA_v );                                   \
                                                                                                                        \
        if( !::microPlasma::mA::serializable::_mA_convert( *this, _mA_s, _mA_v ) )                                      \
        {                                                                                                               \
            _mA_readOwn( _mA_s, _mA_v );                                                                                \
        }                                                                                                               \
                                                                                                                        \
    }                                                                                                                   \
                                                                                                                        \
    void _mA_readOwn( ::microPlasma::mA::ISerializer& _mA_s, ::std::uint32_t _mA_v )                                    \
    {                                                                                                                   \
        using _mA_self = ::std::remove_cv_t<::std::remove_pointer_t<decltype( this )>>;                                 \
                                                                                                                        \
        _mA_readLines<_mA_begin + 1, ::microPlasma::mA::serializable::_mA_lines<_mA_self>()>( _mA_s, _mA_v );           \
    }                                                                                                                   \
                                                                                                                        \
    friend class ::microPlasma::mA::serializable;

/*
 * the version of the record, n: at least 1 and not below the version of the
 * base. serialize() writes it as an uint32_t in front of the members, and
 * deserialize() reads no record that is newer. anywhere in the class with the
 * markers, a name as n declared before it. a class without it writes the
 * version of its base, a chain without any writes none. a base and every
 * class derived from it share one count: a base that changes its members takes
 * a number above the versions of all classes derived from it.
 */
#define mA_SERIALIZABLE_VERSION( n )                                                                                    \
    static constexpr ::std::uint32_t _mA_VERSION = ( n );                                                               \
                                                                                                                        \
    ::std::uint32_t _mA_version() const override                                                                        \
    {                                                                                                                   \
        using _mA_self = ::std::remove_cv_t<::std::remove_pointer_t<decltype( this )>>;                                 \
                                                                                                                        \
        static_assert( _mA_VERSION >= 1,                                                                                \
                       "mA_SERIALIZABLE_VERSION: the version must be 1 or more" );                                      \
        static_assert( ::microPlasma::mA::serializable::_mA_ordered<_mA_self>(),                                        \
                       "mA_SERIALIZABLE_VERSION: the class has no markers of its own" );                                \
        static_assert( ::microPlasma::mA::serializable::_mA_atLeast<_mA_base>( _mA_VERSION ),                           \
                       "mA_SERIALIZABLE_VERSION: lower than the version of the base" );                                 \
                                                                                                                        \
        return( _mA_VERSION );                                                                                          \
    }

/**
 * global variables
 *******************************************************************************
 */

/**
 * global inline functions
 *******************************************************************************
 */

/**
 * interface & classes
 *******************************************************************************
 */
class ISerializer;
class serializable;

namespace serial
{

/*
 * a class with a begin marker of its own has its end marker behind it: false
 * when T breaks that rule, true for every other type. checked where an object
 * is written or read, and for the base a class names: in a class template the
 * checks of a member run only when a walk reaches it, and without an end
 * marker there is no walk. defined behind mA::serializable
 */
template<typename T>
constexpr bool closed();

}   // namespace serial

/*
 * ISerializable - the base of a type that describes itself
 *
 * the type lists its members in serialize() and deserialize(), each with <<
 * and >>, in the same order and with the same types: that order and those
 * types are the format, there is no type tag and no length. s << object and
 * s >> object call the two through the class of the object, so the overrides
 * must be public there; ISerializer is a friend, but that helps only through
 * an ISerializable&. mA::serializable writes the two for a class whose members
 * are marked with the macros above.
 */
class ISerializable
{
    public:
        ISerializable() = default;
        virtual ~ISerializable() = default;

    protected:
        /*
         * writes the members into s, each with <<, in the order deserialize()
         * reads them. called by s << object, under the lock of s; the override
         * must be public.
         */
        virtual void serialize( ISerializer& s )   const = 0;

        /*
         * reads the members back from s, each with >>, in the order and with the
         * types serialize() wrote them. called by s >> object, under the lock of
         * s; the override must be public. a record that ends early: what came is
         * read, the members past the end keep their values, nothing is reported.
         */
        virtual void deserialize( ISerializer& s )       = 0;

    friend class ISerializer;
};

/*
 * ISerializer - the front end of the serialisation: typed << and >> over
 * virtual byte primitives
 *
 * << writes a value, >> reads one, each under lock(). the path is chosen at
 * compile time from the static type of the value, so the format is the static
 * type at the call site: there are no type tags, no length of a record and no
 * conversion of the byte order. s << 5 writes four bytes because 5 is an int;
 * both ends must agree on every type, in order. reading past the end changes
 * nothing past it and reports nothing.
 *
 * a backend supplies write(), read(), lock() and unlock(), and Size(), Purge()
 * and ToArray(); mA::serializer<A> is the one in RAM.
 */
class ISerializer
{
    public:
        ISerializer() = default;
        virtual ~ISerializer() = default;

    protected:
        /*
         * the backend: appends the n bytes at items and returns how many it took,
         * fewer than n only when it has no room. called under lock().
         */
        virtual size_t   write( const void *items, size_t n )   = 0;

        /*
         * the backend: takes up to n of the oldest bytes into items and returns
         * how many, fewer than n when it holds fewer, 0 when it is empty; the
         * bytes of items behind them stay as they were, >> relies on that.
         * called under lock().
         */
        virtual size_t   read( void *items, size_t n )          = 0;

        /*
         * the backend's lock around every whole operation of <<, >>, WriteRaw(),
         * ReadRaw() and FromArray(). an object, a container and every member in
         * it take it again inside, so it must be recursive.
         */
        virtual void     lock()   const                         = 0;

        /*
         * releases it, once for every lock().
         */
        virtual void     unlock() const                         = 0;

        /*
         * appends one byte, for << of a type of one byte that ( uint8_t ) item
         * takes and of std::vector<bool>. default implementations delegate to
         * write()/read(); this one ignores what write() took. derived classes
         * may override for a faster single-byte path.
         */
        virtual void writeOne( uint8_t item )
        {
            write( &item, 1 );
        }

        /*
         * takes one byte into item: true when one came, false when the backend
         * is empty, item unchanged then.
         */
        virtual bool readOne( uint8_t& item )
        {
            return( read( &item, 1 ) == 1 );
        }

    private:
        /*
         * detection traits (SFINAE-style via std::void_t).
         * used by operator<< / operator>> to dispatch to the most efficient
         * serialization path for each container / value type.
         */
        template <typename T, typename = void>
        struct is_iterable : std::false_type { };

        template <typename T>
        struct is_iterable<T, std::void_t<decltype(std::declval<T>().begin()),
                                          decltype(std::declval<T>().end())>> : std::true_type { };

        template <typename T, typename = void>
        struct has_push_back : std::false_type { };

        template <typename T>
        struct has_push_back<T, std::void_t<decltype(std::declval<T>().push_back(std::declval<const typename T::value_type&>()))>> : std::true_type { };

        template <typename T, typename = void>
        struct has_insert : std::false_type { };

        template <typename T>
        struct has_insert<T, std::void_t<decltype(std::declval<T>().insert(std::declval<const typename T::value_type&>()))>> : std::true_type { };

        template <typename T, typename = void>
        struct has_reserve : std::false_type { };

        template <typename T>
        struct has_reserve<T, std::void_t<decltype(std::declval<T>().reserve(std::declval<typename T::size_type>()))>> : std::true_type { };

        template <typename T, typename = void>
        struct has_clear : std::false_type { };

        template <typename T>
        struct has_clear<T, std::void_t<decltype(std::declval<T>().clear())>> : std::true_type { };

        template <typename T, typename = void>
        struct has_data : std::false_type { };

        template <typename T>
        struct has_data<T, std::void_t<decltype(std::declval<T>().data())>> : std::true_type { };

        template <typename T, typename = void>
        struct has_size : std::false_type { };

        template <typename T>
        struct has_size<T, std::void_t<decltype(std::declval<T>().size())>> : std::true_type { };

        template <typename T, typename = void>
        struct has_resize : std::false_type { };

        template <typename T>
        struct has_resize<T, std::void_t<decltype(std::declval<T>().resize(std::declval<typename T::size_type>()))>> : std::true_type { };

        /*
         * std::array detection. std::array<E,N> is iterable but has no
         * push_back / insert / resize; its size is fixed at compile time
         * and must NOT be serialized -- both sides know it from the type.
         */
        template <typename T>
        struct is_std_array : std::false_type { };

        template <typename E, size_t N>
        struct is_std_array<std::array<E, N>> : std::true_type { };

        /*
         * std::vector<bool> is a proxy container: no data(), iterators
         * yield bit-references instead of bool&. it needs its own path.
         */
        template <typename T>
        struct is_vector_bool : std::false_type { };

        template <typename A>
        struct is_vector_bool<std::vector<bool, A>> : std::true_type { };

        /*
         * map-like detection: associative container with key_type + mapped_type.
         * value_type is pair<const Key, Value>, which prevents the generic
         * iterable-path from default-constructing and reading values. instead
         * we serialize key and value separately and insert the result.
         */
        template <typename T, typename = void>
        struct is_map_like : std::false_type { };

        template <typename T>
        struct is_map_like<T, std::void_t<typename T::key_type,
                                          typename T::mapped_type,
                                          decltype(std::declval<T>().emplace(std::declval<typename T::key_type>(),
                                                                              std::declval<typename T::mapped_type>()))>> : std::true_type { };

        /*
         * whether ( uint8_t ) item compiles: a number, bool or enum, or a class
         * that converts to a number. << writes such a type of one byte through
         * writeOne(), any other type of one byte by its bytes.
         */
        template <typename T, typename = void>
        struct is_byte_castable : std::false_type { };

        template <typename T>
        struct is_byte_castable<T, std::void_t<decltype((uint8_t) std::declval<const T&>())>> : std::true_type { };

        /*
         * contiguous + trivially copyable value_type: eligible for bulk
         * memcpy via data() / size(). used for vector<int>, vector<uint8_t>,
         * vector<float>, etc.
         */
        template<typename T>
        static constexpr bool is_bulk_serializable()
        {
            if constexpr ( has_data<T>::value && has_size<T>::value )
            {
                return std::is_trivially_copyable<typename T::value_type>::value;
            }
            else
            {
                return false;
            }
        }

    public:
        /*
         * write/input operations
         ***************************************************************
         */

        /*
         * writes item under lock() and returns the serializer, for a chain. the
         * path, and with it the format, follows from the static type T at
         * compile time; any other type does not compile:
         *   - ISerializable: its serialize(), the whole record under one lock
         *   - std::string: its length as an uint32_t, then its characters
         *   - a C string: the same, the length by strlen(), so no null pointer;
         *     it can be read back only into a std::string
         *   - std::array: its elements without a length, as one block when they
         *     are trivially copyable, else one by one
         *   - std::vector<bool>: its size as an uint32_t, then a byte 0 or 1 each
         *   - a map-like container: its size, then key and value of every entry
         *   - a container with data() and size() of trivially copyable elements:
         *     its size, then the elements as one block
         *   - another container with push_back() or insert(): its size, then the
         *     elements one by one
         *   - any other type of standard layout, a pointer excepted: its bytes as
         *     they lie in memory, padding and any pointer inside included. a type
         *     of a single byte that ( uint8_t ) item takes - a number, bool or
         *     enum, or a class that converts to a number - goes through
         *     writeOne(), as that byte
         * numbers go native-endian. what the backend does not take is not
         * reported here: mA::serializer<A> keeps it in Failed(). item is taken by
         * reference: a static const member written so needs a definition,
         * static constexpr has one.
         */
        template<typename T>
        ISerializer& operator << ( const T& item )
        {
            static_assert( std::is_base_of<ISerializable, T>::value                  ||
                           std::is_same<T, std::string>::value                       ||
                           std::is_convertible<T, const char *>::value               ||
                           is_std_array<T>::value                                    ||
                           is_vector_bool<T>::value                                  ||
                           is_map_like<T>::value                                     ||
                           ( is_iterable<T>::value && is_bulk_serializable<T>() )    ||
                           ( is_iterable<T>::value && has_push_back<T>::value )      ||
                           ( is_iterable<T>::value && has_insert<T>::value )         ||
                           ( std::is_standard_layout<T>::value && !std::is_pointer<T>::value ),
                           "type not serializable: must be ISerializable, std::string, C-string, "
                           "std::array, std::vector<bool>, map-like, iterable with push_back/insert, "
                           "or standard layout" );

            lock();

            if constexpr ( std::is_base_of<ISerializable, T>::value )
            {
                static_assert( serial::closed<T>(), "mA_SERIALIZABLE_BEGIN without mA_SERIALIZABLE_END in this class" );

                item.serialize( *this );
            }
            else if constexpr ( std::is_same<T, std::string>::value )
            {
                uint32_t l = (uint32_t) item.size();

                write( &l, sizeof( l ) );
                write( item.data(), l );
            }
            else if constexpr ( std::is_convertible<T, const char *>::value )
            {
                const char *s = item;
                uint32_t    l = (uint32_t) strlen( s );

                write( &l, sizeof( l ) );
                write( s, l );
            }
            else if constexpr ( is_std_array<T>::value )
            {
                /*
                 * std::array: size is part of the type, don't serialize it.
                 * bulk-copy if the element type is trivially copyable.
                 */
                if constexpr ( std::is_trivially_copyable<typename T::value_type>::value )
                {
                    write( item.data(), item.size() * sizeof( typename T::value_type ) );
                }
                else
                {

                    for( const auto& e : item )
                    {
                        this->operator << ( e );
                    }

                }

            }
            else if constexpr ( is_vector_bool<T>::value )
            {
                /*
                 * std::vector<bool> is packed; no data() and proxy iterators.
                 * serialize as size + one uint8_t per bit.
                 */
                uint32_t s = (uint32_t) item.size();

                write( &s, sizeof( s ) );

                for( bool b : item )
                {
                    writeOne( b ? 1 : 0 );
                }

            }
            else if constexpr ( is_map_like<T>::value )
            {
                /*
                 * map / unordered_map / multimap: serialize key and value
                 * separately to avoid the const-key problem of value_type.
                 */
                uint32_t s = (uint32_t) item.size();

                write( &s, sizeof( s ) );

                for( const auto& kv : item )
                {
                    this->operator << ( kv.first );
                    this->operator << ( kv.second );
                }

            }
            else if constexpr ( is_iterable<T>::value && is_bulk_serializable<T>() )
            {
                /*
                 * contiguous + trivially copyable value_type (vector, etc):
                 * bulk memcpy after the size header.
                 */
                uint32_t s = (uint32_t) item.size();

                write( &s, sizeof( s ) );
                write( item.data(), s * sizeof( typename T::value_type ) );
            }
            else if constexpr ( is_iterable<T>::value &&
                                ( has_push_back<T>::value || has_insert<T>::value ) )
            {
                /*
                 * generic iterable (list, deque, set, unordered_set, ...):
                 * size header + element-wise.
                 */
                uint32_t s = (uint32_t) std::distance( item.begin(), item.end() );

                write( &s, sizeof( s ) );

                for( auto it = item.begin(); it != item.end(); ++it )
                {
                    this->operator << ( *it );
                }

            }
            else if constexpr ( std::is_standard_layout<T>::value )
            {

                if constexpr ( ( sizeof( T ) == sizeof( uint8_t ) ) && ( is_byte_castable<T>::value ) )
                {
                    writeOne( (uint8_t) item );
                }
                else
                {
                    write( (void *) &item, sizeof( item ) );
                }

            }

            unlock();

            return( *this );
        }

        /*
         * read/output operations
         ***************************************************************
         */

        /*
         * reads item under lock() and returns the serializer, for a chain: the
         * counterpart of <<, by the static type T, reading what << wrote for it:
         *   - ISerializable: its deserialize(), the whole record under one lock
         *   - std::string: the length, then that many characters
         *   - std::array: its elements, without a length
         *   - std::vector<bool>: the size, then a byte per element
         *   - a map-like container with clear(): the size, then it is cleared and
         *     every key and value read and emplaced
         *   - a container with data(), size() and resize() of trivially copyable
         *     elements: the size, then it is resized and the elements are read
         *     as one block
         *   - a container with clear() and push_back() or insert(): the size,
         *     then it is cleared and every element read and added
         *   - any other type of standard layout, a pointer excepted: its bytes
         * a C string does not compile, the room behind it is unknown: read a
         * std::string; nor does any other type. reading past the end changes
         * nothing past it and reports nothing. a value takes the bytes that
         * came: none when the end lies before it, its leading bytes when the end
         * falls inside it. a length counts only when all four of its bytes came;
         * otherwise the string or container stays as it was, and the bytes that
         * came are consumed. a string or container whose length came is read up
         * to that length, with old or default values behind the end. a length is
         * not checked against what follows it.
         */
        template<typename T>
        ISerializer& operator >> ( T& item )
        {
            /*
             * raw C-string deserialization is disallowed: the destination
             * buffer size is unknown at this point. use std::string instead.
             */
            static_assert( !std::is_convertible<T, const char *>::value ||
                           std::is_same<T, std::string>::value,
                           "raw C-string deserialization is not supported; use std::string" );

            static_assert( std::is_base_of<ISerializable, T>::value                  ||
                           std::is_same<T, std::string>::value                       ||
                           is_std_array<T>::value                                    ||
                           is_vector_bool<T>::value                                  ||
                           ( is_map_like<T>::value &&
                             has_clear<T>::value )                                   ||
                           ( is_iterable<T>::value && is_bulk_serializable<T>() &&
                             has_resize<T>::value )                                  ||
                           ( is_iterable<T>::value && has_push_back<T>::value &&
                             has_clear<T>::value )                                   ||
                           ( is_iterable<T>::value && has_insert<T>::value &&
                             has_clear<T>::value )                                   ||
                           ( std::is_standard_layout<T>::value && !std::is_pointer<T>::value ),
                           "type not deserializable: must be ISerializable, std::string, "
                           "std::array, std::vector<bool>, map-like with clear(), iterable "
                           "with clear() and push_back/insert, or standard layout" );

            /*
             * a stream may end early: empty, or cut off inside a record.
             *  - a value without a length takes what came: nothing when the
             *    end lies before it, its leading bytes when the end falls
             *    inside it
             *  - a length is used only when all four of its bytes came,
             *    otherwise the string or container stays as it was. the bytes
             *    that did come are consumed, the stream is empty then
             *  - an element is made with its default value before it is read,
             *    so that a container cut off behind its length holds defined
             *    elements
             */
            lock();

            if constexpr ( std::is_base_of<ISerializable, T>::value )
            {
                static_assert( serial::closed<T>(), "mA_SERIALIZABLE_BEGIN without mA_SERIALIZABLE_END in this class" );

                item.deserialize( *this );
            }
            else if constexpr ( std::is_same<T, std::string>::value )
            {
                uint32_t l;

                if( read( &l, sizeof( l ) ) == sizeof( l ) )
                {
                    item.resize( l );

                    if( l != 0 )
                    {
                        read( &item[0], l );
                    }

                }

            }
            else if constexpr ( is_std_array<T>::value )
            {
                /*
                 * std::array: size is part of the type. bulk-copy if
                 * element type allows.
                 */
                if constexpr ( std::is_trivially_copyable<typename T::value_type>::value )
                {
                    read( item.data(), item.size() * sizeof( typename T::value_type ) );
                }
                else
                {

                    for( auto& e : item )
                    {
                        this->operator >> ( e );
                    }

                }

            }
            else if constexpr ( is_vector_bool<T>::value )
            {
                /*
                 * std::vector<bool>: resize to target size, then set each bit
                 * from a uint8_t byte per element.
                 */
                uint32_t s;

                if( read( &s, sizeof( s ) ) == sizeof( s ) )
                {
                    item.clear();
                    item.resize( s );

                    for( uint32_t i = 0; i < s; ++i )
                    {
                        uint8_t b = 0;
                        readOne( b );
                        item[i] = ( b != 0 );
                    }

                }

            }
            else if constexpr ( is_map_like<T>::value )
            {
                /*
                 * map / unordered_map / multimap: read key+value pairs and
                 * emplace them. the container establishes its own invariants
                 * (sorting / hashing) during insertion.
                 */
                uint32_t s;

                if( read( &s, sizeof( s ) ) == sizeof( s ) )
                {
                    item.clear();

                    if constexpr ( has_reserve<T>::value )
                    {
                        item.reserve( s );
                    }

                    for( ; s > 0; --s )
                    {
                        typename T::key_type    k = typename T::key_type();
                        typename T::mapped_type v = typename T::mapped_type();

                        this->operator >> ( k );
                        this->operator >> ( v );
                        item.emplace( std::move( k ), std::move( v ) );
                    }

                }

            }
            else if constexpr ( is_iterable<T>::value && is_bulk_serializable<T>() &&
                                has_resize<T>::value )
            {
                /*
                 * contiguous + trivially copyable + resizable: bulk-read
                 * straight into the container's storage.
                 */
                uint32_t s;

                if( read( &s, sizeof( s ) ) == sizeof( s ) )
                {
                    item.resize( s );
                    read( item.data(), s * sizeof( typename T::value_type ) );
                }

            }
            else if constexpr ( is_iterable<T>::value && has_push_back<T>::value )
            {
                uint32_t s;

                if( read( &s, sizeof( s ) ) == sizeof( s ) )
                {
                    item.clear();

                    if constexpr ( has_reserve<T>::value )
                    {
                        item.reserve( s );
                    }

                    for( ; s > 0; --s )
                    {
                        typename T::value_type it = typename T::value_type(); this->operator >> ( it );
                        item.push_back( std::move( it ) );
                    }

                }

            }
            else if constexpr ( is_iterable<T>::value && has_insert<T>::value )
            {
                /*
                 * set / unordered_set / multiset: elements unwrap naturally
                 * through value_type and insert() re-establishes invariants.
                 */
                uint32_t s;

                if( read( &s, sizeof( s ) ) == sizeof( s ) )
                {
                    item.clear();

                    if constexpr ( has_reserve<T>::value )
                    {
                        item.reserve( s );
                    }

                    for( ; s > 0; --s )
                    {
                        typename T::value_type it = typename T::value_type(); this->operator >> ( it );
                        item.insert( std::move( it ) );
                    }

                }

            }
            else if constexpr ( std::is_standard_layout<T>::value )
            {

                if constexpr ( sizeof( T ) == sizeof( uint8_t ) )
                {
                    readOne( *(uint8_t *) &item );
                }
                else
                {
                    read( (void *) &item, sizeof( item ) );
                }

            }

            unlock();

            return( *this );
        }

        /*
         * how many bytes it holds, not yet read.
         */
        virtual size_t   Size() const = 0;

        /*
         * throws away every byte it holds.
         */
        virtual void     Purge()      = 0;

        /*
         * raw byte-level write: appends the n bytes at items as they are, under
         * lock(), without a length or a format. this and ReadRaw() are the
         * public, locked entry points to the underlying byte stream, for callers
         * that want to bypass the typed operator<< / operator>> interface.
         * returns how many bytes the backend took, fewer than n only for want of
         * memory.
         */
        size_t WriteRaw( const void *items, size_t n )
        {
            uint32_t r;

            lock();
            {
                r = write( items, n );
            }
            unlock();

            return( r );
        }

        /*
         * raw byte-level read: takes up to n of the oldest bytes into items, as
         * they are, under lock(). returns how many came: fewer than n when the
         * serializer holds fewer, 0 when it is empty; the bytes of items behind
         * them stay as they were. a length of one's own is read so and used only
         * when all four bytes came.
         */
        size_t ReadRaw( void *items, size_t n )
        {
            uint32_t r;

            lock();
            {
                r = read( items, n );
            }
            unlock();

            return( r );
        }

        /*
         * array operations
         ***************************************************************
         */

        /*
         * moves every byte it holds into array, which gets a new block of Size()
         * bytes - what it held is released: ToArray() consumes, the serializer
         * is empty afterwards. returns how many bytes array holds.
         */
        virtual size_t   ToArray( mA::unique_ptr<uint8_t[]>& array ) = 0;

        /*
         * as above, for a shared_ptr.
         */
        virtual size_t   ToArray( mA::shared_ptr<uint8_t[]>& array ) = 0;

        /*
         * as above, for a vector: it is resized to Size(), what it held is
         * overwritten.
         */
        virtual size_t   ToArray( std::vector<uint8_t>& array )      = 0;

        /*
         * appends the bytes of array behind those the serializer holds, under
         * lock(): FromArray() appends, it does not replace. returns how many it
         * took, fewer only for want of memory.
         */
        size_t FromArray( const mA::unique_ptr<uint8_t[]>& array )
        {
            uint32_t n;

            lock();
            {
                n = write( array.get(), array.elements() );
            }
            unlock();

            return( n );
        }

        /*
         * as above, for a shared_ptr.
         */
        size_t FromArray( const mA::shared_ptr<uint8_t[]>& array )
        {
            uint32_t n;

            lock();
            {
                n = write( array.get(), array.elements() );
            }
            unlock();

            return( n );
        }

        /*
         * as above, for a vector.
         */
        size_t FromArray( const std::vector<uint8_t>& array )
        {
            uint32_t n;

            lock();
            {
                n = write( array.data(), array.size() );
            }
            unlock();

            return( n );
        }
};

/*
 * serializer - the ready-made backend of ISerializer, in RAM
 *
 * the bytes go into a sta::stream<uint8_t>, in chunks of
 * STREAM::DEFAULT_CHUNKSIZE bytes, so a large record needs no contiguous
 * block. A is the allocator policy of the chunks: A = void takes them from the
 * global operator new/delete, which the kernel routes to its heap. a serializer
 * of another policy, serializer<A>, is a serializer<> and brings only its
 * constructors: code written for the default policy takes a serializer of every
 * policy.
 *
 * Q has no meaning, it is always void: it keeps serializer<> a template, so that a
 * program without a serializer has nothing of it. a compiler that knows a class as
 * the only one behind ISerializer may build it into every call to the interface.
 *
 * every operation of ISerializer takes the serializer's own mP::lock, an
 * object or a container for its whole record, so a record is one step between
 * tasks; the stream below takes no lock. the functions of the stream that
 * would go past that lock are private here; Count(), Failed() and ChunkSize()
 * stay public. nothing waits for bytes: >> on an empty serializer reads
 * nothing, at once. a write that finds no memory takes what fits, as the
 * stream does, and Failed() stays set until Purge(): a record with a gap
 * cannot be told from a whole one otherwise.
 *
 * the lock of the serializer is made mT::create::SHORT_LIVED, in the dynamic
 * part of the kernel heap, as is the unused one of the stream below: a
 * serializer may live for a single record.
 */
template<class A = void, class Q = void>
class serializer;

template<class Q>
class serializer<void, Q>: public ISerializer, public sta::stream<uint8_t>
{
    private:
        /*
         * hide the inherited IStream/stream API from direct calls on the
         * serializer object. direct invocation would bypass the
         * serializer-level lock. use:
         *   - operator<< / operator>> for typed serialization
         *   - WriteRaw / ReadRaw for raw bytes (locked)
         *   - ToArray / FromArray for batch transfers (locked)
         *   - static_cast<IStream<uint8_t>&>(s) for deliberate raw access,
         *     without any lock
         * Count(), Failed() and ChunkSize() remain public; Purge is overridden
         * here (with serializer-lock); Lock/Unlock are hidden because they do
         * nothing on a sta::stream: the serializer's lock is lock()/unlock(),
         * around whole operations.
         */
        using sta::stream<uint8_t>::Write;
        using sta::stream<uint8_t>::Read;
        using sta::stream<uint8_t>::WriteOne;
        using sta::stream<uint8_t>::ReadOne;
        using sta::stream<uint8_t>::Skip;
        using sta::stream<uint8_t>::Lock;
        using sta::stream<uint8_t>::Unlock;

    public:
        /*
         * creates an empty serializer; its stream takes the first chunk from A at
         * once, without memory the first write fetches it.
         */
        serializer()
            : sta::stream<uint8_t>()
        {
        }

    protected:
        /*
         * as above, with the chunks taken from a and given back to d: the
         * constructors of serializer<A> hand over the functions of A.
         */
        serializer( allocator_t a, deallocator_t d )
            : sta::stream<uint8_t>( STREAM::DEFAULT_CHUNKSIZE, a, d )
        {
        }

    public:
        serializer( const serializer& other )              = delete;
        serializer& operator = ( const serializer& other ) = delete;

        /*
         * takes over the bytes of other, with its Failed(); other is left empty.
         * takes neither lock: neither serializer may be in use by another task
         * meanwhile.
         */
        serializer( serializer&& other )
            : sta::stream<uint8_t>( std::move( other ) )
        {
        }

        /*
         * takes over the bytes of the stream other, to read them as records, say;
         * other is left empty. takes no lock.
         */
        serializer( sta::stream<uint8_t>&& other )
            : sta::stream<uint8_t>( std::move( other ) )
        {
        }

        /*
         * exchanges the bytes with other, with Failed(): other then holds what
         * this serializer held. takes neither lock.
         */
        serializer& operator = ( serializer&& other )
        {
            return( (serializer&) sta::stream<uint8_t>::operator = ( std::move( other ) ) );
        }

        /*
         * exchanges the bytes with the stream other, as above.
         */
        serializer& operator = ( sta::stream<uint8_t>&& other )
        {
            swap( (sta::stream<uint8_t>&) *this, other );
            return( *this );
        }

        virtual ~serializer() = default;

        /*
         * typed serialization goes through ISerializer, also for a single
         * uint8_t. a serializer is a stream of uint8_t as well, and the
         * operators of that stream take an uint8_t without any conversion:
         * without these two they would be chosen for an uint8_t, past the
         * serializer lock and returning the stream - in "s << u8 << u32" the
         * uint32_t would be cut to one byte. taking the serializer itself,
         * these match better.
         * limited to uint8_t, every other type keeps its usual overload
         * resolution, and as friends they hide nothing of ISerializer. a
         * plain parameter "const uint8_t&" would not do: "s << 5" would then
         * be ambiguous between these and the template of ISerializer
         */
        template<typename U, typename = typename std::enable_if<std::is_same<U, uint8_t>::value>::type>
        friend ISerializer& operator << ( serializer& s, const U& item )
        {
            return( s.ISerializer::operator << ( item ) );
        }

        /*
         * as above, for reading: as ISerializer::operator >> ( item ).
         */
        template<typename U, typename = typename std::enable_if<std::is_same<U, uint8_t>::value>::type>
        friend ISerializer& operator >> ( serializer& s, U& item )
        {
            return( s.ISerializer::operator >> ( item ) );
        }

    public:
        /*
         * how many bytes it holds, not yet read; under the lock. Count() tells the
         * same without it.
         */
        virtual size_t Size() const
        {
            uint32_t n;

            lock();
            {
                n = sta::stream<uint8_t>::Count();
            }
            unlock();

            return( n );
        }

        /*
         * throws away every byte under the lock, gives the chunks back to A and
         * clears Failed(), as Purge() of the stream.
         */
        virtual void Purge()
        {

            lock();
            {
                sta::stream<uint8_t>::Purge();
            }
            unlock();

        }

        /*
         * takes the serializer's lock - an mP::lock: recursive, with priority
         * inheritance, without a timeout; waits while another task holds it.
         * every operation takes it for itself; a task that holds it across
         * several operations makes them one step. it is broken when its owner is
         * blocked and another task asks for it, see mP::lock.
         */
        mP_INLINE virtual void lock() const
        {
            _lock.Lock();
        }

        /*
         * releases it, once for every lock().
         */
        mP_INLINE virtual void unlock() const
        {
            _lock.Unlock();
        }

        /*
         * array operations
         ***************************************************************
         */

        /*
         * as ISerializer::ToArray( array ), under the lock: array gets a new block
         * from its own allocator - what it held is released first - and every
         * byte moves into it. returns how many bytes array holds: 0 for an empty
         * serializer, and 0 when the block found no memory; array is empty then,
         * and in the latter case the bytes stay in the serializer.
         */
        virtual size_t ToArray( mA::unique_ptr<uint8_t[]>& array )
        {
            uint32_t n;

            lock();
            {
                n = sta::stream<uint8_t>::ToArray( array );
            }
            unlock();

            return( n );
        }

        /*
         * as above, for a shared_ptr: it lets go of its former block, which lives
         * on while other pointers share it.
         */
        virtual size_t ToArray( mA::shared_ptr<uint8_t[]>& array )
        {
            uint32_t n;

            lock();
            {
                n = sta::stream<uint8_t>::ToArray( array );
            }
            unlock();

            return( n );
        }

        /*
         * as ISerializer::ToArray( array ), under the lock: array is resized to
         * Size() and every byte moves into it. the vector's allocation is not
         * checked: it needs room for Size() bytes.
         */
        virtual size_t ToArray( std::vector<uint8_t>& array )
        {
            uint32_t n;

            lock();
            {
                n = sta::stream<uint8_t>::ToArray( array );
            }
            unlock();

            return( n );
        }

    protected:
        /*
         * the byte primitives of ISerializer on the stream, called under the
         * lock. write(): appends the n bytes, as Write() of the stream; returns
         * how many it took, fewer for want of memory, and then Failed() is set.
         */
        mP_INLINE virtual size_t write( const void *items, size_t n )
        {
            return( sta::stream<uint8_t>::Write( (const uint8_t *) items, n ) );
        }

        /*
         * takes up to n bytes, as Read() of the stream; returns how many.
         */
        mP_INLINE virtual size_t read( void *items, size_t n )
        {
            return( sta::stream<uint8_t>::Read( (uint8_t *) items, n ) );
        }

        /*
         * appends one byte, as WriteOne() of the stream; a byte not taken shows in
         * Failed().
         */
        mP_INLINE virtual void writeOne( uint8_t item )
        {
            sta::stream<uint8_t>::WriteOne( item );
        }

        /*
         * takes one byte, as ReadOne() of the stream: false when it is empty, item
         * unchanged then.
         */
        mP_INLINE virtual bool readOne( uint8_t& item )
        {
            return( sta::stream<uint8_t>::ReadOne( item ) );
        }

    private:
        mutable mP::lock _lock { mT::create::SHORT_LIVED };
};

/*
 * serializer<A> - a serializer whose chunks come from the policy A and go back to
 * it
 *
 * it is a serializer<> and brings only its constructors, which hand the functions
 * of A to the base, and its assignments. the policy belongs to the chunks: the
 * bytes of a stream of another policy bring theirs along.
 */
template<class A, class Q>
class serializer: public serializer<void, Q>
{
    public:
        /*
         * creates an empty serializer; its stream takes the first chunk from A at
         * once, without memory the first write fetches it.
         */
        serializer()
            : serializer<void, Q>( &A::allocate, &A::deallocate )
        {
        }

        serializer( const serializer& other )              = delete;
        serializer& operator = ( const serializer& other ) = delete;

        /*
         * takes over the bytes of other, with its Failed(); other is left empty.
         * takes neither lock.
         */
        serializer( serializer&& other )
            : serializer()
        {
            swap( static_cast<sta::stream<uint8_t>&>( *this ), static_cast<sta::stream<uint8_t>&>( other ) );
        }

        /*
         * takes over the bytes of the stream other, of any policy; other is left
         * empty. takes no lock.
         */
        serializer( sta::stream<uint8_t>&& other )
            : serializer()
        {
            swap( static_cast<sta::stream<uint8_t>&>( *this ), other );
        }

        /*
         * exchanges the bytes with other, as serializer<> does.
         */
        serializer& operator = ( serializer&& other )
        {
            serializer<void, Q>::operator = ( std::move( other ) );
            return( *this );
        }

        /*
         * exchanges the bytes with the stream other, of any policy.
         */
        serializer& operator = ( sta::stream<uint8_t>&& other )
        {
            serializer<void, Q>::operator = ( std::move( other ) );
            return( *this );
        }

};

/*
 * the second way, through the macros above: a class whose members say
 * themselves that they are stored. mA::serializable holds once in the program
 * what is the same for every such class: the version, the order of the levels
 * of a chain of derived classes and the hook for older versions. mA::serial
 * holds the types the macros declare
 */
class serializable;

namespace serial
{

template<uint32_t L>
struct line_t
{   // the line of a member: its access function is overloaded on it
};

template<typename T>
using type_t = T;                               // T as written, also an array: type_t<int32_t[2]> r;

template<typename B = serializable>
using base_t = B;                               // mA_SERIALIZABLE_BEGIN() without a base

struct none_t
{   // no member on this line
    static constexpr bool     member = false;
    static constexpr uint32_t since  = 0;
};

template<typename P, P p, uint32_t V>
struct member_t
{   // a member: where it lies in its class, and the version it came with
    static constexpr bool     member  = true;
    static constexpr P        pointer = p;
    static constexpr uint32_t since   = V;
};

struct root_t
{   // the level of mA::serializable itself
};

template<typename C, typename L>
struct level_t: public L
{   // the level of class C, above the level L of the class with markers below it
};

template<typename P>
struct owner;                                   // the class a pointer to member points into

template<typename M, typename C>
struct owner<M C::*>
{
    using type = C;
};

/*
 * true when T is no array, or one whose bytes go out right. an array goes
 * through ISerializer as one block of bytes. that is right only for trivially
 * copyable elements without pointers. an array of char would go as a C string,
 * one of a single byte through the cast of the path for single bytes
 */
template<typename T>
constexpr bool arrayOk()
{

    if constexpr( std::is_array<T>::value )
    {
        using element_t = std::remove_cv_t<std::remove_all_extents_t<T>>;

        return( std::is_trivially_copyable<element_t>::value && !std::is_pointer<element_t>::value &&
                !std::is_same<std::remove_cv_t<std::remove_extent_t<T>>, char>::value && ( sizeof( T ) > 1 ) );
    }
    else
    {
        return( true );
    }

}

/*
 * true when T is not volatile, or trivially copyable. a volatile class that is
 * not trivially copyable finds no begin() and would go as a memory image
 */
template<typename T>
constexpr bool volatileOk()
{
    return( !std::is_volatile<T>::value || std::is_trivially_copyable<std::remove_cv_t<T>>::value );
}

}   // namespace serial

/*
 * serializable - the base of a class whose members declare themselves stored
 *
 * a class derives from it - once, publicly and not virtually, directly or
 * through its base - and marks its members with the macros above; it writes
 * neither serialize() nor deserialize(). they come from here: the version, if
 * the chain has one, then the members of every level, the base first. a class
 * can still override the two, publicly, and call those of mA::serializable
 * inside, to check values or to take a lock of its own, say.
 */
class serializable: public ISerializable
{
    public:
        /*
         * writes the record into s: the version as an uint32_t, if the class or
         * a base has mA_SERIALIZABLE_VERSION, then the members of every level,
         * the base first, each level in the order of its declarations, each
         * member with its static type. nothing else: no type tag, no length.
         * called by s << object, under the lock of s; an override must stay
         * public.
         */
        virtual void serialize( ISerializer& s ) const override
        {
            uint32_t version = _mA_version();               // of the most derived class

            if( version != 0 )
            {
                s << version;
            }

            _mA_write( s );                                 // the most derived class, it calls its bases
        }

        /*
         * reads the record from s, as serialize() wrote it: the version first, if
         * the chain has one, then level by level, the base first: convertVersion()
         * of the level, if its class declares one; when it does not, or returns
         * false, the members of the level by since - a member newer than the
         * record keeps its value. a newer record is not read, its rest stays in
         * s; nor one whose version did not come whole, those bytes are consumed:
         * the object stays as it was. a record that ends early: what came is
         * read, a member past the end keeps its value, nothing is reported.
         * called by s >> object, under the lock of s; an override must stay
         * public.
         */
        virtual void deserialize( ISerializer& s ) override
        {
            uint32_t own     = _mA_version();
            uint32_t version = 0;

            if( own == 0 )
            {
                _mA_read( s, 0 );                           // no version: all members
            }
            else if( ( s.ReadRaw( &version, sizeof( version ) ) == sizeof( version ) ) && ( version <= own ) )
            {
                _mA_read( s, version );
            }

        }

    protected:
        serializable() = default;

        static constexpr uint32_t _mA_VERSION = 0;      // no version unless mA_SERIALIZABLE_VERSION says so

        /*
         * the hook for older records, per class: called while a record is read,
         * for every class with markers that declares it itself, before its own
         * members are read, with the version of the record - also the class's
         * own, 0 when the chain has none. true: it has read them, false: they
         * are read by since. the bases are read before, each by this rule;
         * readMembers() reads the own members by since, for values that are
         * recalculated afterwards. not called for a newer record, nor for one
         * whose version did not come whole, nor in a class without markers of
         * its own. called directly, virtual only so that override checks the
         * signature, bool convertVersion( mA::ISerializer&, uint32_t ). this one
         * returns false.
         */
        virtual bool convertVersion( ISerializer&, uint32_t )
        {
            return( false );
        }

        /*
         * reads the own members of class C from s, by since: not those of its
         * bases, and without convertVersion(); a member newer than version keeps
         * its value. for convertVersion(), to read first and recalculate
         * afterwards: readMembers( *this, s, version ). C needs markers of its
         * own.
         */
        template<typename C>
        static void readMembers( C& object, ISerializer& s, uint32_t version )
        {
            static_assert( _mA_hasEnd<C>(), "readMembers: the class has no markers of its own, it would read the members of its base" );

            object.C::_mA_readOwn( s, version );
        }

        /*
         * reads the whole record without its version from s, by the rules of
         * deserialize(): every level, the base first, with convertVersion() and
         * since, as a record of the version given. for a deserialize() of its
         * own. a version newer than currentVersion() is not refused here, the
         * caller limits it
         */
        void readRecord( ISerializer& s, uint32_t version )
        {
            _mA_read( s, version );
        }

        /*
         * the version written: the one of the most derived class, its own or that
         * of a base; 0 when the chain has none, and then none is written
         */
        uint32_t currentVersion() const
        {
            return( _mA_version() );
        }

        /*
         * the version of the class, here 0: none. overridden by
         * mA_SERIALIZABLE_VERSION, not by hand.
         */
        virtual uint32_t _mA_version() const
        {
            return( _mA_VERSION );
        }

        /*
         * writes the members of every level, the base first; overridden by
         * mA_SERIALIZABLE_END, not by hand. the pointer it returns is always
         * nullptr: its type names the level, for the check of the base.
         */
        virtual serial::root_t *_mA_write( ISerializer& s ) const = 0;

        /*
         * reads them as a record of the version given; overridden by
         * mA_SERIALIZABLE_END, not by hand.
         */
        virtual void            _mA_read( ISerializer& s, uint32_t version ) = 0;

    public:
        /*
         * for the code of the macros. mA::serializable is a friend of every
         * class with markers
         ***************************************************************
         */

        /*
         * declared only, for decltype: what _mA_write() of B returns.
         */
        template<typename B>
        static auto _mA_levelOf() -> decltype( std::declval<const B&>()._mA_write( std::declval<ISerializer&>() ) );

        template<typename B>
        using _mA_level_t = std::remove_pointer_t<decltype( _mA_levelOf<B>() )>;      // the level _mA_write() of B points to

        /*
         * the members of B and its bases, not virtual. nothing when the next
         * class with markers is mA::serializable itself
         */
        template<typename B>
        static void _mA_writeOf( [[maybe_unused]] const B& object, [[maybe_unused]] ISerializer& s )
        {

            if constexpr( !std::is_same<_mA_level_t<B>, serial::root_t>::value )
            {
                object.B::_mA_write( s );
            }

        }

        /*
         * as _mA_writeOf(), for reading: _mA_read() of B with the version given.
         */
        template<typename B>
        static void _mA_readOf( [[maybe_unused]] B& object, [[maybe_unused]] ISerializer& s, [[maybe_unused]] uint32_t version )
        {

            if constexpr( !std::is_same<_mA_level_t<B>, serial::root_t>::value )
            {
                object.B::_mA_read( s, version );
            }

        }

        /*
         * convertVersion() of C, if C declares it itself, not virtual; false when
         * C declares none
         */
        template<typename C>
        static bool _mA_convert( [[maybe_unused]] C& object, [[maybe_unused]] ISerializer& s, [[maybe_unused]] uint32_t version )
        {

            if constexpr( std::is_same<typename serial::owner<decltype( &C::convertVersion )>::type, C>::value )
            {
                static_assert( std::is_convertible<decltype( &C::convertVersion ), bool (C::*)( ISerializer&, uint32_t )>::value,
                               "convertVersion: declare it as bool convertVersion( mA::ISerializer&, uint32_t ) override" );

                return( object.C::convertVersion( s, version ) );
            }
            else
            {
                return( false );
            }

        }

        template<typename C>
        static constexpr bool _mA_hasBegin()
        {   // C declares _mA_begins() itself: it has a begin marker of its own
            return( _mA_ownsBegin<C>( 0 ) );
        }

        template<typename C>
        static constexpr bool _mA_hasEnd()
        {   // C declares _mA_write() itself: it has an end marker of its own
            return( _mA_ownsEnd<C>( 0 ) );
        }

        template<typename C>
        static constexpr bool _mA_ordered()
        {   // both markers of C, the begin marker first

            if constexpr( _mA_hasBegin<C>() && _mA_hasEnd<C>() )
            {
                return( C::_mA_begin < C::_mA_end );
            }
            else
            {
                return( false );
            }

        }

        template<typename C>
        static constexpr uint32_t _mA_lines()
        {   // the lines strictly between the markers of C, none unless they are in order

            if constexpr( _mA_ordered<C>() )
            {
                return( C::_mA_end - C::_mA_begin - 1 );
            }
            else
            {
                return( 0 );
            }

        }

        template<typename C>
        static constexpr bool _mA_inside( [[maybe_unused]] uint32_t line )
        {   // the line lies between the markers of C. missing markers, or markers out of order, report themselves

            if constexpr( _mA_ordered<C>() )
            {
                return( ( C::_mA_begin < line ) && ( line < C::_mA_end ) );
            }
            else
            {
                return( true );
            }

        }

        template<typename C>
        static constexpr bool _mA_single()
        {   // exactly one base mA::serializable, public and not virtual
            return( std::is_base_of<serializable, C>::value && std::is_convertible<const C *, const serializable *>::value &&
                    _mA_downTo<C>( 0 ) );
        }

        /*
         * the comparisons with a version of 0 stay in branches that are not
         * instantiated: they would be pointless comparisons with zero, and IAR
         * warns about them
         */
        template<typename C, uint32_t V>
        static constexpr bool _mA_since()
        {   // since is at most the version of the class

            if constexpr( V == 0 )
            {
                return( true );
            }
            else
            {
                return( V <= C::_mA_VERSION );
            }

        }

        template<typename B>
        static constexpr bool _mA_atLeast( [[maybe_unused]] uint32_t version )
        {   // a version not below the one of the base

            if constexpr( B::_mA_VERSION == 0 )
            {
                return( true );
            }
            else
            {
                return( version >= B::_mA_VERSION );
            }

        }

    private:
        template<typename C>
        static constexpr auto _mA_ownsBegin( int ) -> decltype( static_cast<void>( &C::_mA_begins ), true )
        {
            return( std::is_same<typename serial::owner<decltype( &C::_mA_begins )>::type, C>::value );
        }

        template<typename C>
        static constexpr bool _mA_ownsBegin( ... )
        {
            return( false );
        }

        template<typename C>
        static constexpr auto _mA_ownsEnd( int ) -> decltype( static_cast<void>( &C::_mA_write ), true )
        {
            return( std::is_same<typename serial::owner<decltype( &C::_mA_write )>::type, C>::value );
        }

        template<typename C>
        static constexpr bool _mA_ownsEnd( ... )
        {
            return( false );
        }

        template<typename C>
        static constexpr auto _mA_downTo( int ) -> decltype( static_cast<void>( static_cast<C *>( std::declval<serializable *>() ) ), true )
        {   // the cast down exists only from a single base that is not virtual
            return( true );
        }

        template<typename C>
        static constexpr bool _mA_downTo( ... )
        {
            return( false );
        }

};

namespace serial
{

template<typename T>
constexpr bool closed()
{

    if constexpr( std::is_base_of<serializable, T>::value )
    {
        return( !serializable::_mA_hasBegin<T>() || serializable::_mA_ordered<T>() );
    }
    else
    {
        return( true );
    }

}

}   // namespace serial

/**
 * class inline functions
 *******************************************************************************
 */

/**
 * namespace end
 *******************************************************************************
 */
};  // namespace mA
};  // namespace microPlasma

#endif

