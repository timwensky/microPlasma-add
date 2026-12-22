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
 * microplasma smart shared pointer
 *
 ******************************************************************************/
#ifndef __mA_ptr_HPP__
#define __mA_ptr_HPP__

/**
 * include files
 *******************************************************************************
 */
#include <memory>
#include <utility>
#include <algorithm>
#include <string>
#include <vector>
#include <string.h>
#include <cstring>
#include "microPlasma.hpp"
#include "mA_allocator.hpp"
#include "mA_smartbase.hpp"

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

/*
 * unique_ptr
 *******************************************************************
 *
 * one owner of one object T, allocated through the allocator policy A:
 * allocate and deallocate as static members, A = void the global
 * operator new and delete, which the kernel routes to its heap. a block
 * keeps the deallocator it came with, so a pointer of another policy
 * that takes it over frees it where it came from. a pointer built
 * without arguments is empty; operator () allocates and constructs.
 * unique_ptr<T[], A> is the array form, unique_ptr<void> the carrier
 * for any of them. a pointer of another policy, unique_ptr<T, A>, is a
 * unique_ptr<T> and brings only its constructors and assignments: code
 * written for the default policy takes a pointer of every policy.
 *
 * whatever changes what a pointer holds runs under the scheduler lock
 * (LockScheduler()): the constructors and the destructor of T, and
 * allocate and deallocate of A, are called inside it and must not wait.
 *
 * IMPORTANT DESIGN DECISION:
 * Unlike std::unique_ptr, this pointer intentionally implements
 * "move-on-copy" semantics: the copy constructor transfers ownership
 * and leaves the source as nullptr. This allows the pointer to be
 * passed through APIs that require CopyConstructible types while
 * preserving unique ownership invariants.
 *
 * This is a deliberate choice to guarantee uniqueness at all times,
 * even in contexts where only a copy constructor is invoked (e.g. by
 * legacy code paths or template code that does not use std::move).
 *
 * Consequence: do NOT store in STL containers that assume classical
 * copy semantics (std::vector<unique_ptr> will behave unexpectedly).
 * Use operator=, operator () ( other ) or transfer().
 *
 * The 'mutable' qualifier on _data_p and _elements is required to
 * allow the steal-on-copy behavior from a const source object.
 *
 * NOTE
 * equals() with a pointer - here and in shared_ptr - is a template that
 * takes only a pointer to T or to a class derived from T. so a number - 0
 * too, which would also be a null pointer constant - is compared as a T: on
 * a unique_ptr<uint32_t>, equals( 0 ) is true when it holds a 0. whether a
 * pointer is empty, !p tells
 */
template<class T, class A = void>
class unique_ptr;

namespace smart
{
    /*
     * true for a unique_ptr of any type and policy, also for the carrier.
     */
    template<class X>
    struct is_unique: std::false_type { };

    template<class T, class A>
    struct is_unique<unique_ptr<T, A>>: std::true_type { };

};

template<class T>
class unique_ptr<T, void>: public allocator<void>
{
    public:
        using element_type = T;

    protected:
        /*
         * true for every unique_ptr with the SAME element type T, whatever its
         * allocator.
         *
         * the greedy variadic constructor below must not swallow its own
         * family. excluding only the injected-class-name still lets
         * unique_ptr<T, A2> through, and for a NON-CONST LVALUE the greedy
         * constructor then beats the purpose-built converting constructors:
         * both bind by identity, and the less cv-qualified binding wins. it
         * would then placement-new T from the smart pointer itself - which,
         * while operator bool was implicit, silently built a wrong object
         */
        template<class X>  struct is_same_carrier : std::is_same<X, unique_ptr<void>> { };
        template<class A2> struct is_same_carrier< unique_ptr<T, A2> > : std::true_type { };

    public:

        /*
         * an empty pointer: nothing is allocated until operator ().
         */
        unique_ptr()
            : _data_p( nullptr ),
              _elements( 0 )
        {
        }

//        unique_ptr( bool allocate )
//            : unique_ptr()
//        {
//
//            if( allocate )
//            {
//                operator () ();
//            }
//
//        }

        /*
         * a new object, a copy of *source_p, as operator () ( source_p ). source_p
         * is not taken over: unique_ptr<T> p( new T ) copies the object and loses
         * the one from new. a source_p that is nullptr gives an empty pointer.
         */
        unique_ptr( const T *source_p )
            : unique_ptr()
        {
            operator () ( source_p );
        }

        /*
         * as unique_ptr( const T *source_p ).
         */
        unique_ptr( T *source_p )
            : unique_ptr()
        {
            operator () ( const_cast<const T *>( source_p ) );
        }

        /*
         * a new object, a copy of source, as operator () ( source ).
         */
        unique_ptr( const T& source )
            : unique_ptr()
        {
            operator () ( source );
        }

        /*
         * a new object, constructed from args, as operator () ( args... ). one
         * argument that is a unique_ptr of the same T or a unique_ptr<void> goes to
         * the constructors that take it over instead. a bare nullptr is an argument
         * for T as well: it goes to T( nullptr ), not to an empty pointer.
         */
        template<class... Args,
                 typename std::enable_if<
                     !( sizeof...(Args) == 1 &&
                        ( is_same_carrier<typename std::decay<Args>::type>::value && ... ) )
                 >::type* = nullptr>
        unique_ptr( Args&&... args )
            : unique_ptr()
        {
            operator () ( std::forward<Args>( args )... );
        }

        /*
         * takes the object of other over; other is empty afterwards. copying
         * transfers: through a const reference, a parameter by value and a lambda
         * that captures by value as well. copy() is the call that copies.
         */
        unique_ptr( const unique_ptr& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * takes ownership of the other unique_ptr,
         * other will be nullptr afterwards.
         *
         * Note: 'other' is an lvalue expression (even though its type
         * is an rvalue reference). The static_cast makes the delegation
         * to the copy constructor explicit and unambiguous.
         */
        unique_ptr( unique_ptr&& other )
            : unique_ptr( static_cast<const unique_ptr&>( other ) )
        {
        }

        /*
         * takes the object of a pointer to a class T2 derived from T over, as
         * unique_ptr( const unique_ptr& other ); other is empty afterwards. T needs
         * a virtual destructor, see below, and must be the first base of T2: the
         * address is taken over as it is, not adjusted to the base.
         */
        /*
         * CONVERTING TO A BASE: THE BASE NEEDS A VIRTUAL DESTRUCTOR
         *
         * these constructors and the matching assignments take the block over
         * as it is, so the destination holds a unique_ptr<Base> and release()
         * destroys through the STATIC type - it calls _data_p->~T() with
         * T = Base.
         *
         * with a virtual ~Base that is correct and ~Derived runs. with a
         * NON-VIRTUAL ~Base the derived part is silently never destroyed.
         * measured: ~Base 1, ~Derived 0.
         *
         * carrying the real destructor along would cost one pointer on EVERY
         * unique_ptr in the system, converted or not, so it is deliberately not
         * done: the rule "a base you delete through needs a virtual
         * destructor" is the same one C++ has always had, and it is the
         * caller's to keep
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        unique_ptr( const unique_ptr<T2, A2>& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * as above, for a non-const lvalue.
         */
        /*
         * NON-CONST lvalue of a derived carrier. without it the greedy
         * variadic constructor wins here and placement-news T from the smart
         * pointer itself.
         *
         * !is_same keeps the same-T case out on purpose: for T2 == T the copy
         * constructor is the route, for a pointer of every policy
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        unique_ptr( unique_ptr<T2, A2>& other )
            : unique_ptr( static_cast<const unique_ptr<T2, A2>&>( other ) )
        {
        }

        /*
         * as above, for an rvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        unique_ptr( unique_ptr<T2, A2>&& other )
            : unique_ptr( static_cast<const unique_ptr<T2, A2>&>( other ) )
        {
        }

        /*
         * takes the block of a unique_ptr<void> over; other is empty afterwards.
         * nothing is checked: other must hold a T. a T[] taken out here compiles,
         * and reset() then destroys one element instead of all.
         */
        unique_ptr( const unique_ptr<void>& other );

        /*
         * destroys and frees what it holds and takes the object of other over, as
         * operator () ( other ); other is empty afterwards - also through a const
         * reference. with itself nothing changes.
         */
        const unique_ptr& operator = ( const unique_ptr& other )
        {
            operator () ( other );
            return( *this );
        }

        /*
         * takes ownership of the other unique_ptr,
         * other will be nullptr afterwards
         */
        const unique_ptr& operator = ( unique_ptr&& other )
        {
            operator () ( other );
            return( *this );
        }

        /*
         * as operator = ( const unique_ptr& other ), from a pointer to a class T2
         * derived from T; as for the converting constructor, T needs a virtual
         * destructor and must be the first base of T2.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        const unique_ptr& operator = ( const unique_ptr<T2, A2>& other )
        {
            operator () ( other );
            return( *this );
        }

        /*
         * as above, for an rvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        const unique_ptr& operator = ( unique_ptr<T2, A2>&& other )
        {
            operator () ( other );
            return( *this );
        }

        /*
         * destroys and frees what it holds, then as
         * unique_ptr( const unique_ptr<void>& other ).
         */
        const unique_ptr& operator = ( const unique_ptr<void>& other );

        /*
         * as reset(): destroys the object and frees its block.
         */
        ~unique_ptr()
        {
            reset();
        }

        /*
         * as operator () ( const unique_ptr& source ), from a pointer to a class T2
         * derived from T; as for the converting constructor, T needs a virtual
         * destructor and must be the first base of T2.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        mP_INLINE
        T *operator () ( const unique_ptr<T2, A2>& source )
        {
            LockScheduler()
            {
                release<false>();
                claim( source );
            }
            UnlockScheduler();

            return( _data_p );
        }

        /*
         * as above, for a non-const lvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        mP_INLINE
        T *operator () ( unique_ptr<T2, A2>& source )
        {
            return( operator () ( static_cast<const unique_ptr<T2, A2>&>( source ) ) );
        }

        /*
         * as above, for an rvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        mP_INLINE
        T *operator () ( unique_ptr<T2, A2>&& source )
        {
            return( operator () ( static_cast<const unique_ptr<T2, A2>&>( source ) ) );
        }

        /*
         * gives it a new object, constructed from args, and returns its address. an
         * object in a block of its own policy is destroyed and the new one built in
         * the same block; a block of another policy goes back there and a new one
         * comes from A. with no args a trivially default constructible T is left
         * uninitialised in a new block, and set to T() - zero for a number - in a
         * reused one.
         *   the object  OK
         *   nullptr     the allocation failed; the pointer is empty
         * args must not refer to the object it holds: that is destroyed first.
         */
        template<class... Args,
                 typename std::enable_if<
                     !( sizeof...(Args) == 1 &&
                        ( is_same_carrier<typename std::decay<Args>::type>::value && ... ) )
                 >::type* = nullptr>
        T *operator () ( Args&&... args )
        {
            LockScheduler()
            {

                if( _data_p != nullptr )
                {

                    if constexpr ( !std::is_trivially_destructible<T>::value )
                    {
                        _data_p->~T();
                    }

                    if( this->_d == this->_myD )
                    {
                        new( _data_p ) T( std::forward<Args>( args )... );
                    }
                    else
                    {
                        restore<true>();
                    }

                }

                if( _data_p == nullptr )
                {
                    this->_d = this->_myD;      // the new block is A's: an empty pointer taken over may carry another deallocator

                    if( _data_p = (T *) this->_a( sizeof( T ) ); _data_p != nullptr )
                    {

                        if constexpr ( ( sizeof...( Args ) != 0 ) || !std::is_trivially_default_constructible<T>::value )
                        {
                            new( _data_p ) T( std::forward<Args>( args )... );
                        }

                        _elements = 1;
                    }

                }

            }
            UnlockScheduler();

            return( _data_p );
        }

        /*
         * as above, the new object a copy of source.
         */
        T *operator () ( const T& source )
        {
            LockScheduler()
            {

                if( _data_p != nullptr )
                {

                    if constexpr ( !std::is_trivially_destructible<T>::value )
                    {
                        _data_p->~T();
                    }

                    if( this->_d == this->_myD )
                    {
                        new( _data_p ) T( source );
                    }
                    else
                    {
                        restore<true>();
                    }

                }

                if( _data_p == nullptr )
                {
                    this->_d = this->_myD;      // the new block is A's: an empty pointer taken over may carry another deallocator

                    if( _data_p = (T *) this->_a( sizeof( T ) ); _data_p != nullptr )
                    {
                        new( _data_p ) T( source );
                        _elements = 1;
                    }

                }

            }
            UnlockScheduler();

            return( _data_p );
        }

        /*
         * as operator () ( *source_p ): the new object is a copy of *source_p, and
         * source_p is not taken over. nullptr empties it, as reset(), and returns
         * nullptr.
         */
        mP_INLINE
        T *operator () ( const T *source_p )
        {

            if( source_p == nullptr )
            {
                reset(); return( nullptr );
            }

            return( operator () ( *source_p ) );
        }

        /*
         * as above.
         */
        mP_INLINE
        T *operator () ( T *source_p )
        {
            return( operator () ( const_cast<const T *>( source_p ) ) );
        }

        /*
         * destroys and frees what it holds and takes the object of source over;
         * source is empty afterwards - also through a const reference. with itself
         * nothing changes. returns the address it holds now, nullptr when source
         * was empty.
         */
        mP_INLINE
        T *operator () ( const unique_ptr& source )
        {

            if( this != &source )       // faster than copy-and-swap ideom
            {
                LockScheduler()
                {
                    release<false>();
                    claim( source );
                }
                UnlockScheduler();
            }

            return( _data_p );
        }

        /*
         * makes it a copy of source: the new object is a copy of *source, built as
         * by operator () ( *source ); source keeps its own. an empty source empties
         * it too; with itself nothing happens. when the allocation fails it is
         * empty.
         */
        mP_INLINE
        void copy( const unique_ptr& source )
        {

            if( this != &source )
            {
                operator () ( source.get() );
            }

        }

        /*
         * as copy( const unique_ptr& source ), from a pointer to a class T2 derived
         * from T; source keeps its object. of a T2 only its part T is copied: the
         * new object is a T.
         */
        /*
         * without this and the one below, a source of a derived class and a
         * carrier reach copy( const unique_ptr& ) through a temporary built by a
         * converting constructor, which takes the object of source over and
         * destroys it. a pointer to a T stays out: it goes to the form above,
         * which knows the pointer itself
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        mP_INLINE
        void copy( const unique_ptr<T2, A2>& source )
        {
            operator () ( static_cast<const T *>( source.get() ) );
        }

        /*
         * as copy( const unique_ptr& source ), from a carrier that holds a T;
         * source keeps it. nothing is checked: source must be empty or hold a T.
         */
        template<class A2>
        mP_INLINE
        void copy( const unique_ptr<void, A2>& source )
        {
            operator () ( static_cast<const T *>( source.get() ) );
        }

        /*
         * hands the block out and leaves the pointer empty, destroying nothing:
         * data_p receives the object, nullptr when it is empty; elements the count
         * and deallocator the function that frees the block. the caller owns the
         * block then: it destroys the object and calls deallocator( data_p ).
         */
        mP_INLINE
        void transfer( T*& data_p, size_t& elements, deallocator_t& deallocator )
        {
            LockScheduler()
            {
                data_p      = _data_p;
                elements    = _elements;
                deallocator = this->_d;

                restore<false>();
            }
            UnlockScheduler();
        }

        /*
         * destroys the object and gives its block back through the deallocator
         * that came with it; the pointer is empty then. an empty pointer stays as
         * it is.
         */
        mP_INLINE
        void reset()
        {
            LockScheduler()
            {
                release();
            }
            UnlockScheduler();
        }

        /*
         * compares the objects, with operator == of T: true when both are empty, or
         * both hold an object and the two are equal. == and != compare the
         * addresses instead.
         */
        bool equals( const unique_ptr& source ) const
        {
            bool equal;

            if( equal = ( _elements == source._elements ); equal )
            {

                if( _elements != 0 )
                {
                    equal = ( *_data_p == *source._data_p );
                }

            }

            return( equal );
        }

        /*
         * true when it holds an object equal to source; false when it is empty.
         */
        bool equals( const T& source ) const
        {
            bool equal;

            if( equal = ( _elements != 0 ); equal )
            {
                equal = ( *_data_p == source );
            }

            return( equal );
        }

        /*
         * as equals( *source_p ); a source_p that is nullptr equals an empty
         * pointer.
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        bool equals( const U *source_p ) const
        {
            bool equal;

            if( source_p == nullptr )
            {
                equal = ( _data_p == nullptr );
            }
            else
            {
                equal = equals( *source_p );
            }

            return( equal );
        }

        /*
         * as equals( const unique_ptr& source ), for a pointer of another policy or
         * to a base or derived class of T; source is not touched.
         */
        /*
         * deep comparison against a unique_ptr with a DIFFERENT carrier type.
         *
         * without this, equals( const unique_ptr& ) is the only candidate and
         * reaching it means materialising a unique_ptr<T, A> temporary from
         * the operand - built by the STEALING copy constructor. the operand
         * is emptied and its object destroyed when the temporary dies
         */
        template<class T2, class A2,
                 typename std::enable_if<std::is_same   <T, T2>::value ||
                                         std::is_base_of<T, T2>::value ||
                                         std::is_base_of<T2, T>::value, void>::type* = nullptr>
        bool equals( const unique_ptr<T2, A2>& source ) const
        {
            bool equal;

            if( equal = ( _elements == source.elements() ); equal )
            {

                if( _elements != 0 )
                {
                    equal = ( *_data_p == *source.get() );
                }

            }

            return( equal );
        }

        /*
         * as equals( const unique_ptr& source ), for a carrier; source is not
         * touched. nothing is checked: source must be empty or hold a T.
         */
        /*
         * without this, the carrier reaches equals( const unique_ptr& ) through
         * a temporary that takes its block over and destroys it
         */
        template<class A2>
        bool equals( const unique_ptr<void, A2>& source ) const
        {
            bool equal;

            if( equal = ( _elements == source.elements() ); equal )
            {

                if( _elements != 0 )
                {
                    equal = ( *_data_p == *static_cast<const T *>( source.get() ) );
                }

            }

            return( equal );
        }

        // underlying pointer operations :
        /*
         * the address of the object; nullptr when it is empty.
         */
        mP_INLINE
        explicit operator T* () const
        {
            return( _data_p );
        }

        /*
         * the object; the pointer must not be empty.
         */
        mP_INLINE
        T& operator * () const
        {
            return( *_data_p );
        }

        /*
         * the address of the object, for access to its members.
         */
        mP_INLINE
        T *operator -> () const
        {
            return( _data_p );
        }

        /*
         * true when it holds an object, false when it is empty.
         */
        /*
         * explicit: without it the integral promotion that follows makes
         * p > 0, p + 1, int n = p and switch( p ) compile silently.
         * if( p ) and !p still work - those are contextual conversions
         */
        mP_INLINE
        explicit operator bool () const
        {
            return( _data_p != nullptr );
        }

        /*
         * true when the address it holds is p; == nullptr is true when it is empty.
         */
        mP_INLINE
        bool operator == ( const void *p ) const
        {
            return( _data_p == p );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const void *p ) const
        {
            return( _data_p != p );
        }

        /*
         * compares the addresses, not the objects - equals() compares those. two
         * pointers are equal only when both are empty, or it is the same pointer.
         */
        mP_INLINE
        bool operator == ( const unique_ptr& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const unique_ptr& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * as == above, for a pointer of another policy or to a base or derived
         * class of T: the two addresses are compared as their common base. p is
         * not touched.
         */
        /*
         * comparison against a unique_ptr with a DIFFERENT carrier type -
         * another allocator, or a related element type.
         *
         * without these the only viable candidate is
         * operator == ( const unique_ptr& ), and reaching it means
         * materialising a unique_ptr<T, A> temporary from the operand. that
         * temporary is built by the STEALING copy constructor, so the
         * comparison empties its right hand operand and destroys the object
         * when the temporary dies at the end of the full expression.
         *
         * these read get() directly, so no temporary is ever built.
         *
         * is_same covers a different allocator for ANY element type -
         * is_base_of<T, T> is false for non-class T, so int / enum / float
         * carriers need it. the is_base_of pair covers a related element
         * type in either direction, and leaves an unrelated carrier
         * SFINAE'd out so it stays the hard error it is today.
         *
         * both sides are lifted to the common base before comparing, so the
         * address stays right under multiple inheritance
         */
        template<class T2, class A2,
                 typename std::enable_if<std::is_same   <T, T2>::value ||
                                         std::is_base_of<T, T2>::value ||
                                         std::is_base_of<T2, T>::value, void>::type* = nullptr>
        mP_INLINE
        bool operator == ( const unique_ptr<T2, A2>& p ) const
        {
            using common_t = typename std::conditional<std::is_base_of<T, T2>::value, T, T2>::type;

            return( static_cast<const common_t *>( _data_p ) ==
                    static_cast<const common_t *>( p.get()  ) );
        }

        /*
         * the opposite of == p.
         */
        template<class T2, class A2,
                 typename std::enable_if<std::is_same   <T, T2>::value ||
                                         std::is_base_of<T, T2>::value ||
                                         std::is_base_of<T2, T>::value, void>::type* = nullptr>
        mP_INLINE
        bool operator != ( const unique_ptr<T2, A2>& p ) const
        {
            return( !operator == ( p ) );
        }

        /*
         * as == above, for a carrier: true when it holds the same address. p is
         * not touched.
         */
        /*
         * without these two, the carrier reaches == ( const unique_ptr& ) through
         * a temporary that takes its block over and destroys it
         */
        template<class A2>
        mP_INLINE
        bool operator == ( const unique_ptr<void, A2>& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        template<class A2>
        mP_INLINE
        bool operator != ( const unique_ptr<void, A2>& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * the address of the object; nullptr when it is empty.
         */
        mP_INLINE
        T *get() const
        {
            return( _data_p );
        }

        /*
         * how many T it holds: 1, or 0 when it is empty.
         */
        mP_INLINE
        size_t elements() const
        {
            return( _elements );
        }

        /*
         * how many bytes it holds: elements() * sizeof( T ).
         */
        mP_INLINE
        size_t length() const
        {
            return( _elements * sizeof( T ) );
        }

        /*
         * exchanges the objects of first and second, with their deallocators.
         */
        friend void swap( unique_ptr& first, unique_ptr& second )
        {
            LockScheduler()
            {
                T      *swap_p = first. _data_p;
                first. _data_p = second._data_p;
                second._data_p = swap_p;

                size_t  swap     = first. _elements;
                first. _elements = second._elements;
                second._elements = swap;

                deallocator_t d = first. _d;
                first. _d       = second._d;
                second._d       = d;
            }
            UnlockScheduler();
        }

    protected:
        mutable T      *_data_p;
        mutable size_t  _elements;

    protected:
        template<bool DEALLOCATE, bool RESET = true>
        void restore() const
        {

            if constexpr ( DEALLOCATE )
            {
                this->_d( _data_p );
            }

            if constexpr ( RESET )
            {
                _data_p   = nullptr;
                _elements = 0;
                this->_d  = this->_myD;
            }

        }

        template<bool RESET = true>
        void release()
        {

            if( _data_p != nullptr )
            {

                if constexpr ( !std::is_trivially_destructible<T>::value )
                {
                    _data_p->~T();
                }

                restore<true, RESET>();
            }

        }

        mP_INLINE
        void claim( const unique_ptr& other )
        {
            _data_p   = other._data_p;
            _elements = other._elements;
            this->_d  = other._d;

            other.restore<false>();
        }

        /*
         * the same from a pointer to a class T2 derived from T.
         */
        template<class T2, class A2>
        mP_INLINE
        void claim( const unique_ptr<T2, A2>& other )
        {
            _data_p   = other._data_p;
            _elements = other._elements;
            this->_d  = other._d;

            other.template restore<false>();
        }

        template<class T2, class A2>
        friend class unique_ptr;
};

/*
 * unique_ptr<T[], A> - one owner of an array of T that knows its element count
 *
 * as unique_ptr<T, A>, for n elements of T: copying transfers, the block keeps
 * its deallocator, whatever changes the array runs under the scheduler lock,
 * and the NOTE there applies as well. elements() counts the T, length() the
 * bytes. a new array of a trivially default constructible T is left
 * uninitialised unless operator () ( n, true ) asks for T(). for T = char
 * there are a constructor and an assignment from a C string and from a
 * std::string, which copy the terminator along, and strlen() and ToString().
 */
template<class T>
class unique_ptr<T[], void>: public allocator<void>
{
    public:
        using element_type = T;

        /*
         * an empty array: nothing is allocated.
         */
        unique_ptr()
            : _data_p( nullptr ),
              _elements( 0 )
        {
        }

        /*
         * an array of n elements, as operator () ( n ); n 0 gives an empty array.
         */
        explicit unique_ptr( size_t n )
            : unique_ptr()
        {
            operator () ( n );
        }

        /*
         * an array of n elements, copies of source[0] to source[n - 1], as
         * operator () ( source, n ).
         */
        unique_ptr( const T source[], size_t n )
            : unique_ptr()
        {
            operator () ( source, n );
        }

        /*
         * an array of copies of the elements of source; an empty source gives an
         * empty array.
         */
        unique_ptr( const std::vector<T>& source )
            : unique_ptr()
        {
            operator () ( source.data(), source.size() );
        }

        /*
         * takes the array of other over; other is empty afterwards. copying
         * transfers, as for unique_ptr<T, A> - through a const reference as well.
         */
        unique_ptr( const unique_ptr& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * takes ownership of the other unique_ptr,
         * other will be nullptr afterwards.
         *
         * Note: see comment on unique_ptr<T>::unique_ptr(&&) regarding
         * the static_cast.
         */
        unique_ptr( unique_ptr&& other )
            : unique_ptr( static_cast<const unique_ptr&>( other ) )
        {
        }

        /*
         * T = char only: a copy of the C string c with its terminator, so
         * elements() is strlen( c ) + 1. c must not be nullptr. when the allocation
         * fails the array is empty.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        unique_ptr( const char c[] )
            : unique_ptr()
        {
            size_t n = std::strlen( c ) + 1;        // copy 0 terminator

            LockScheduler()
            {

                if( _data_p = (char *) this->_a( n * sizeof( char ) ); _data_p != nullptr )
                {
                    _elements = n;
                    memcpy( _data_p, c, n );
                }

            }
            UnlockScheduler();
        }

        /*
         * as above, from s: s.length() + 1 elements, the terminator included.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        unique_ptr( const std::string& s )
            : unique_ptr()
        {
            uint32_t n = s.length() + 1;

            LockScheduler()
            {

                if( _data_p = (char *) this->_a( n * sizeof( char ) ); _data_p != nullptr )
                {
                    _elements = n;
                    memcpy( _data_p, s.c_str(), n );
                }

            }
            UnlockScheduler();
        }

        /*
         * takes the block of a unique_ptr<void> over as an array; other is empty
         * afterwards. nothing is checked: other must hold an array of T, or one T.
         */
        unique_ptr( const unique_ptr<void>& other );

        /*
         * destroys and frees the array it holds and takes the array of other
         * over, as operator () ( other ); other is empty afterwards - also through
         * a const reference. with itself nothing changes.
         */
        const unique_ptr& operator = ( const unique_ptr& other )
        {
            operator () ( other );
            return( *this );
        }

        /*
         * takes ownership of the other unique_ptr,
         * other will be nullptr afterwards
         */
        const unique_ptr& operator = ( unique_ptr&& other )
        {
            operator () ( other );
            return( *this );
        }

        /*
         * T = char only: destroys and frees the array and holds a copy of the C
         * string c with its terminator, as operator () ( c, strlen( c ) + 1 ).
         * c must not be nullptr, nor point into the array it holds.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const unique_ptr& operator = ( const char c[] )
        {
            operator () ( c, std::strlen( c ) + 1 );    // include 0-terminator
            return( *this );
        }

        /*
         * as above, from s with the terminator.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const unique_ptr& operator = ( const std::string& s )
        {
            operator () ( s.c_str(), s.length() + 1 );  // include 0-terminator
            return( *this );
        }

        /*
         * destroys and frees the array it holds, then as
         * unique_ptr( const unique_ptr<void>& other ).
         */
        const unique_ptr& operator = ( const unique_ptr<void>& other );

        /*
         * destroys and frees the array and holds copies of the elements of v, as
         * operator () ( v.data(), v.size() ); an empty v leaves it empty.
         */
        const unique_ptr& operator = ( const std::vector<T>& v )
        {
            operator () ( v.data(), v.size() );
            return( *this );
        }

        /*
         * as reset(): destroys the elements and frees the block.
         */
        ~unique_ptr()
        {
            reset();
        }

        /*
         * destroys and frees the array and allocates a new one of n elements;
         * returns its address. every element is built with T(), but a trivially
         * default constructible T is left uninitialised - operator () ( n, true )
         * sets it to T(), zero for a number.
         *   the array  OK
         *   nullptr    n is 0, or the allocation failed; the array is empty then
         */
        T *operator () ( size_t n )
        {

            if( n == 0 )
            {
                reset();
            }
            else
            {
                LockScheduler()
                {
                    release();
                    this->_d = this->_myD;      // the new block is A's: an empty pointer taken over may carry another deallocator

                    if( _data_p = (T *) this->_a( n * sizeof( T ) ); _data_p != nullptr )
                    {
                        _elements = n;

                        if constexpr ( !std::is_trivially_default_constructible<T>::value )
                        {
                            T *obj_p = &_data_p[n];

                            do
                            {
                                --obj_p; new( obj_p ) T();
                            }
                            while( obj_p != _data_p );

                        }

                    }

                }
                UnlockScheduler();
            }

            return( _data_p );
        }

        /*
         * as operator () ( n ), but construct decides for every T: true builds each
         * element with T(), zero for a number; false builds none, not even of a
         * class T. reset() still runs their destructors: the caller builds them.
         */
        T *operator () ( size_t n, bool construct )
        {

            if( n == 0 )
            {
                reset();
            }
            else
            {
                LockScheduler()
                {
                    release();
                    this->_d = this->_myD;      // the new block is A's: an empty pointer taken over may carry another deallocator

                    if( _data_p = (T *) this->_a( n * sizeof( T ) ); _data_p != nullptr )
                    {
                        _elements = n;

                        if( construct )
                        {
                            T *obj_p = &_data_p[n];

                            do
                            {
                                --obj_p; new( obj_p ) T();
                            }
                            while( obj_p != _data_p );

                        }

                    }

                }
                UnlockScheduler();
            }

            return( _data_p );
        }

        /*
         * destroys and frees the array and holds a new one, copies of source[0] to
         * source[n - 1] - memcpy for a trivially copyable T, the copy constructor
         * otherwise. returns its address; nullptr for n 0 or when the allocation
         * fails, and the array is empty then. source must not point into the array
         * it holds: that is freed first.
         */
        T *operator () ( const T source[], size_t n )
        {

            if( n == 0 )
            {
                reset();
            }
            else
            {
                LockScheduler()
                {
                    release();
                    this->_d = this->_myD;      // the new block is A's: an empty pointer taken over may carry another deallocator

                    if( _data_p = (T *) this->_a( n * sizeof( T ) ); _data_p != nullptr )
                    {
                        _elements = n;

                        if constexpr ( std::is_trivially_copyable<T>::value )
                        {
                            memcpy( _data_p, source, n * sizeof( T ) );
                        }
                        else
                        {

                            do
                            {
                                --n; new( &_data_p[n] ) T( source[n] );
                            }
                            while( n != 0 );

                        }

                    }

                }
                UnlockScheduler();
            }

            return( _data_p );
        }

        /*
         * as operator () ( const unique_ptr& source ), with a copy of the elements of a vector,
         * or for T = char of a string with its terminator, in a new array from the
         * policy of this one.
         */
        T *operator () ( const std::vector<T>& source )
        {
            return( operator () ( make( source.data(), source.size() ) ) );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        T *operator () ( const char c[] )
        {
            return( operator () ( make( c, std::strlen( c ) + 1 ) ) );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        T *operator () ( const std::string& s )
        {
            return( operator () ( make( s.c_str(), s.length() + 1 ) ) );
        }

        /*
         * destroys and frees the array it holds and takes the array of source
         * over; source is empty afterwards - also through a const reference. with
         * itself nothing changes. returns the address it holds now.
         */
        mP_INLINE
        T *operator () ( const unique_ptr& source )
        {

            if( this != &source )           // faster than copy-and-swap ideom
            {
                LockScheduler()
                {
                    release<false>();
                    claim( source );
                }
                UnlockScheduler();
            }

            return( _data_p );
        }

        /*
         * makes it a copy of source, as operator () ( source.get(),
         * source.elements() ); source keeps its own. an empty source empties it;
         * with itself nothing happens.
         */
        mP_INLINE
        void copy( const unique_ptr& source )
        {

            if( this != &source )
            {
                operator () ( source.get(), source.elements() );
            }

        }

        /*
         * as copy( const unique_ptr& source ), from a carrier that holds an array
         * of T, or one T; source keeps it. nothing is checked.
         */
        /*
         * without this a carrier reaches copy( const unique_ptr& ) through a
         * temporary built by a converting constructor, which takes the array of
         * source over and destroys it
         */
        template<class A2>
        mP_INLINE
        void copy( const unique_ptr<void, A2>& source )
        {
            operator () ( static_cast<const T *>( source.get() ), source.elements() );
        }

        /*
         * as for unique_ptr<T, A>: hands the block out and leaves the array empty,
         * destroying nothing; elements receives the count. the caller destroys the
         * elements and calls deallocator( data_p ).
         */
        mP_INLINE
        void transfer( T*& data_p, size_t& elements, deallocator_t& deallocator )
        {
            LockScheduler()
            {
                data_p      = _data_p;
                elements    = _elements;
                deallocator = this->_d;

                restore<false>();
            }
            UnlockScheduler();
        }

        /*
         * destroys the elements, the last first, and gives the block back through
         * the deallocator that came with it; the array is empty then.
         */
        mP_INLINE
        void reset()
        {
            LockScheduler()
            {
                release();
            }
            UnlockScheduler();
        }

        /*
         * compares the elements, with operator == of T: true when both hold the
         * same number of elements and these are equal one by one - two empty arrays
         * as well. == and != compare the addresses instead.
         */
        bool equals( const unique_ptr& source ) const
        {
            bool equal;

            if( equal = ( _elements == source._elements ); equal )
            {

                for( uint32_t i = 0; ( i < _elements ) && ( equal ); ++i )
                {
                    equal = ( _data_p[i] == source._data_p[i] );
                }

            }

            return( equal );
        }

        /*
         * true when it holds at least n elements and the first n equal source[0]
         * to source[n - 1]: it compares the beginning, the array may hold more. n 0
         * is always true, also for an empty array.
         */
        bool equals( const T source[], size_t n ) const
        {
            bool equal;

            if( equal = ( _elements >= n ); equal )
            {

                for( uint32_t i = 0; ( i < n ) && ( equal ); ++i )
                {
                    equal = ( _data_p[i] == source[i] );
                }

            }

            return( equal );
        }

        /*
         * as equals( const unique_ptr& source ), for an array of another policy;
         * source is not touched.
         */
        /*
         * same defect, array carrier: only the allocator can differ here.
         * without these, a unique_ptr<T[], A> temporary is materialised and
         * the comparison destroys EVERY element of its operand
         */
        template<class A2>
        bool equals( const unique_ptr<T[], A2>& source ) const
        {
            bool equal;

            if( equal = ( _elements == source.elements() ); equal )
            {

                for( uint32_t i = 0; ( i < _elements ) && ( equal ); ++i )
                {
                    equal = ( _data_p[i] == source.get()[i] );
                }

            }

            return( equal );
        }

        /*
         * as equals( const unique_ptr& source ), for a carrier that holds an array
         * of T, or one T; source is not touched. nothing is checked.
         */
        /*
         * without this, the carrier reaches equals( const unique_ptr& ) through
         * a temporary that takes its block over and destroys it
         */
        template<class A2>
        bool equals( const unique_ptr<void, A2>& source ) const
        {
            bool equal;

            if( equal = ( _elements == source.elements() ); equal )
            {
                const T *source_p = static_cast<const T *>( source.get() );

                for( uint32_t i = 0; ( i < _elements ) && ( equal ); ++i )
                {
                    equal = ( _data_p[i] == source_p[i] );
                }

            }

            return( equal );
        }

        /*
         * element idx, as a reference to write through; idx is not checked against
         * elements().
         */
        /*
         * index operations
         *
         * Note: the const overload returns T BY VALUE (not by reference).
         * This is intentional: because unique_ptr has move-on-copy semantics,
         * a user who binds a reference via const_ref = container[idx] would
         * end up with a dangling reference after any copy of container.
         * Returning by value yields a stable snapshot that survives such
         * transfers.
         *
         * The non-const overload returns T& as usual for in-place writes.
         */
        mP_INLINE
        T& operator [] ( size_t idx )
        {
            return( _data_p[idx] );
        }

        /*
         * a copy of element idx - by value, see above; idx is not checked.
         */
        mP_INLINE
        T  operator [] ( size_t idx ) const
        {
            return( _data_p[idx] );
        }

        // underlying pointer operations :
        /*
         * the address of the first element; nullptr when it is empty.
         */
        mP_INLINE
        explicit operator T* () const
        {
            return( _data_p );
        }

        /*
         * the first element; the array must not be empty.
         */
        mP_INLINE
        T& operator * () const
        {
            return( *_data_p );
        }

        /*
         * the address of the first element, for access to its members.
         */
        mP_INLINE
        T *operator -> () const
        {
            return( _data_p );
        }

        /*
         * true when it holds elements, false when it is empty.
         */
        /*
         * explicit: without it the integral promotion that follows makes
         * p > 0, p + 1, int n = p and switch( p ) compile silently.
         * if( p ) and !p still work - those are contextual conversions
         */
        mP_INLINE
        explicit operator bool () const
        {
            return( _data_p != nullptr );
        }

        /*
         * a std::vector of copies of the elements, implicitly; its memory comes
         * from the allocator of the vector, not from A.
         */
        mP_INLINE
        operator std::vector<T> () const
        {
            return( std::vector<T>( _data_p, _data_p + _elements ) );
        }

        /*
         * T = char only: as ToString(), implicitly.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        operator std::string () const
        {
            return( ToString() );
        }

        /*
         * true when the address it holds is p; == nullptr is true when it is empty.
         */
        mP_INLINE
        bool operator == ( const void *p ) const
        {
            return( _data_p == p );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const void *p ) const
        {
            return( _data_p != p );
        }

        /*
         * compares the addresses, not the elements - equals() compares those.
         */
        mP_INLINE
        bool operator == ( const unique_ptr& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const unique_ptr& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * as == above, for an array of another policy; p is not touched.
         */
        /*
         * same defect, array carrier: only the allocator can differ here.
         * without these, a unique_ptr<T[], A> temporary is materialised and
         * the comparison destroys EVERY element of its operand
         */
        template<class A2>
        mP_INLINE
        bool operator == ( const unique_ptr<T[], A2>& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        template<class A2>
        mP_INLINE
        bool operator != ( const unique_ptr<T[], A2>& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * as == above, for a carrier: true when it holds the same address. p is
         * not touched.
         */
        /*
         * without these two, the carrier reaches == ( const unique_ptr& ) through
         * a temporary that takes its block over and destroys it
         */
        template<class A2>
        mP_INLINE
        bool operator == ( const unique_ptr<void, A2>& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        template<class A2>
        mP_INLINE
        bool operator != ( const unique_ptr<void, A2>& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * the address of the first element; nullptr when it is empty.
         */
        mP_INLINE
        T *get() const
        {
            return( _data_p );
        }

        /*
         * how many elements it holds; 0 when it is empty.
         */
        mP_INLINE
        size_t elements() const
        {
            return( _elements );
        }

        /*
         * how many bytes it holds: elements() * sizeof( T ).
         */
        mP_INLINE
        size_t length() const
        {
            return( _elements * sizeof( T ) );
        }

        /*
         * a std::vector of copies of the elements, as the conversion above.
         */
        std::vector<T> ToVector() const
        {
            return( std::vector<T>( _data_p, _data_p + _elements ) );
        }

        /*
         * T = char only: a std::string of the strlen() characters before the first
         * 0; empty for an empty array.
         */
        template<class Q = T>
        typename std::enable_if<std::is_same<Q, char>::value, std::string>::type
        /*std::string*/ ToString() const
        {
            return( std::string( _data_p, strlen() ) );
        }

        /*
         * T = char only: how many characters come before the first 0, elements()
         * when there is none; 0 for an empty array. elements() and length() count
         * the whole buffer instead.
         */
        template<class Q = T>
        typename std::enable_if<std::is_same<Q, char>::value, size_t>::type
        /*size_t*/ strlen() const
        {

            if( _elements > 0 )
            {
                /*
                 * memchr instead of strnlen, with the same result: strnlen is
                 * POSIX and not ISO C. a C library may leave it out in strict
                 * ISO mode, or mark it deprecated beside the secure functions
                 */
                const char *end_p = (const char *) ::memchr( _data_p, 0, _elements );

                return( ( end_p != nullptr ) ? (size_t) ( end_p - _data_p ) : (size_t) _elements );
            }

            return( 0 );
        }

        /*
         * exchanges the arrays of first and second, with their element counts and
         * deallocators.
         */
        friend void swap( unique_ptr& first, unique_ptr& second )
        {
            LockScheduler()
            {
                T      *swap_p = first._data_p;
                first. _data_p = second._data_p;
                second._data_p = swap_p;

                size_t  swap     = first._elements;
                first. _elements = second._elements;
                second._elements = swap;

                deallocator_t d = first. _d;
                first. _d       = second._d;
                second._d       = d;
            }
            UnlockScheduler();
        }

    protected:
        mutable T      *_data_p;
        mutable size_t  _elements;

    protected:
        template<bool DEALLOCATE, bool RESET = true>
        void restore() const
        {

            if constexpr ( DEALLOCATE )
            {
                this->_d( _data_p );
            }

            if constexpr ( RESET )
            {
                _data_p   = nullptr;
                _elements = 0;
                this->_d  = this->_myD;
            }

        }

        template<bool RESET = true>
        void release()
        {

            if( _data_p != nullptr )
            {

                if constexpr ( !std::is_trivially_destructible<T>::value )
                {
                    T *obj_p = &_data_p[_elements];

                    do
                    {
                        --obj_p; obj_p->~T();
                    }
                    while( obj_p != _data_p );

                }

                restore<true, RESET>();
            }

        }

        mP_INLINE
        void claim( const unique_ptr& other )
        {
            _data_p   = other._data_p;
            _elements = other._elements;
            this->_d  = other._d;

            other.restore<false>();
        }

        /*
         * a new array with a copy of the n elements of source, from the policy of
         * this one.
         */
        unique_ptr make( const T source[], size_t n ) const
        {
            unique_ptr array;

            array.setPolicy( this->_a, this->_myD );
            array( source, n );

            return( array );
        }

        friend class unique_ptr<void>;
};

/*
 * unique_ptr<void> — type-erased generic container
 *******************************************************************
 *
 * one owner, as unique_ptr<T, A>: copying transfers, and whatever
 * changes the carrier runs under the scheduler lock. it never
 * allocates: a typed pointer, scalar or array, goes in through the
 * constructor or operator =, and it comes back out through the
 * constructor or operator = of a typed pointer.
 *
 * PURPOSE:
 * Generic container that can hold a unique_ptr<T> of any type T.
 * Intended for use cases like heterogeneous queues or generic
 * object pools where type erasure is required but RTTI is not
 * available.
 *
 * HOW TYPE ERASURE WORKS:
 * When a unique_ptr<T2> is claimed, a captureless lambda that
 * calls T2's destructor is stored as function pointer in _dtor.
 * This preserves destruction semantics across the type erasure
 * step without relying on RTTI or virtual functions.
 *
 * The _length member carries additional information:
 *   positive  -> sizeof(T2), with non-trivial destructor to call
 *   negative  -> sizeof(T2), with trivial destructor (skip loop)
 *   zero      -> empty container
 *
 * CONTRACT:
 * The user is responsible for only casting/extracting the pointer
 * back to a type compatible with the one originally stored. There
 * are no runtime checks. Mis-use leads to undefined behavior.
 *
 * LIMITATION:
 * Polymorphic storage via a base class pointer will only invoke
 * the destructor of the static type seen at claim<T2> time. For
 * proper polymorphic destruction the base class must have a
 * virtual destructor AND the stored type must be the base class.
 * In general: store the concrete type, not a base class pointer.
 *
 * PRACTICE:
 * Keep the round trip in ONE place. Nothing records what went in,
 * so the only thing that makes an extraction correct is the
 * matching insertion - and that pairing can only be checked if a
 * reader sees both at once. A carrier filled in one module and
 * emptied in another is a contract with nobody to read it.
 *
 * The silent case to watch for: an array unique_ptr holding n
 * elements, extracted as a scalar unique_ptr, compiles cleanly
 * and then runs ONE destructor instead of n. "compatible type"
 * above includes the array versus scalar distinction, and
 * nothing will remind you.
 */
template<>
class unique_ptr<void> final: public allocator<void>
{
    public:
        using dtor_t = void (*) ( const void * );

    public:
        /*
         * an empty carrier.
         */
        unique_ptr()
            : _data_p( nullptr ),
              _elements( 0 ),
              _length( 0 ),
              _dtor( nullptr )
        {
        }

        /*
         * takes the block of other over, with all it records; other is empty
         * afterwards - through a const reference as well.
         */
        unique_ptr( const unique_ptr& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * takes ownership of the other unique_ptr,
         * other will be nullptr afterwards.
         *
         * Note: see comment on unique_ptr<T>::unique_ptr(&&) regarding
         * the static_cast.
         */
        unique_ptr( unique_ptr&& other )
            : unique_ptr( static_cast<const unique_ptr&>( other ) )
        {
        }

        /*
         * takes the object of a typed scalar pointer over and records the
         * destructor and the size of T2, so reset() destroys it right; other is
         * empty afterwards.
         */
        template<class T2, class A2>
        unique_ptr( const unique_ptr<T2, A2>& other )
        {
            LockScheduler()
            {
                claim<T2, A2>( other );
            }
            UnlockScheduler();
        }

        /*
         * as above, for an array: records the destructor and the size of one T2,
         * so reset() destroys every element.
         */
        template<class T2, class A2>
        unique_ptr( const unique_ptr<T2[], A2>& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * destroys what it holds, through the recorded destructor, and takes the
         * block of other over; other is empty afterwards - through a const
         * reference as well. with itself nothing changes.
         */
        const unique_ptr& operator = ( const unique_ptr& other )
        {

            if( this != &other )
            {
                LockScheduler()
                {
                    release<false>();
                    claim( other );
                }
                UnlockScheduler();
            }

            return( *this );
        }

        /*
         * destroys what it holds and takes the object of a typed scalar pointer
         * over, as the constructor above; other is empty afterwards.
         */
        template<class T2, class A2>
        const unique_ptr& operator = ( const unique_ptr<T2, A2>& other )
        {
            LockScheduler()
            {
                release<false>();
                claim( other );
            }
            UnlockScheduler();

            return( *this );
        }

        /*
         * as above, for an array: records the destructor and the size of one T2,
         * so reset() destroys every element.
         */
        template<class T2, class A2>
        const unique_ptr& operator = ( const unique_ptr<T2[], A2>& other )
        {
            LockScheduler()
            {
                release<false>();
                claim( other );
            }
            UnlockScheduler();

            return( *this );
        }

        /*
         * as reset().
         */
        ~unique_ptr()
        {
            reset();
        }

        /*
         * hands the block out and leaves the carrier empty, destroying nothing:
         * the block, its element count, its deallocator, the destructor of one
         * element and length - the size of ONE element, negative when its
         * destructor need not run; not length(). the caller owns the block then.
         */
        mP_INLINE
        void transfer( void*& data_p, size_t& elements, deallocator_t& deallocator, dtor_t& dtor, int32_t& length )
        {
            LockScheduler()
            {
                data_p      = _data_p;
                elements    = _elements;
                deallocator = this->_d;
                dtor        = _dtor;
                length      = _length;

                restore<false>();
            }
            UnlockScheduler();
        }

        /*
         * destroys every element through the recorded destructor and gives the
         * block back through its deallocator; the carrier is empty then.
         */
        mP_INLINE
        void reset()
        {
            LockScheduler()
            {
                release();
            }
            UnlockScheduler();
        }

        // underlying pointer operations :
        /*
         * the address of the block; nullptr when it is empty.
         */
        mP_INLINE
        explicit operator void * () const
        {
            return( _data_p );
        }

        /*
         * true when it holds a block, false when it is empty.
         */
        /*
         * explicit: without it the integral promotion that follows makes
         * p > 0, p + 1, int n = p and switch( p ) compile silently.
         * if( p ) and !p still work - those are contextual conversions
         */
        mP_INLINE
        explicit operator bool () const
        {
            return( _data_p != nullptr );
        }

        /*
         * true when the address it holds is p; == nullptr is true when it is empty.
         */
        mP_INLINE
        bool operator == ( const void *p ) const
        {
            return( _data_p == p );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const void *p ) const
        {
            return( _data_p != p );
        }

        /*
         * compares the addresses of two carriers.
         */
        mP_INLINE
        bool operator == ( const unique_ptr& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const unique_ptr& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * as above, with a typed pointer, scalar or array: true when it holds the
         * same address. p is not touched.
         */
        /*
         * without these two, the typed pointer reaches
         * == ( const unique_ptr& ) through a temporary carrier that takes its
         * object over and destroys it
         */
        template<class T2, class A2>
        mP_INLINE
        bool operator == ( const unique_ptr<T2, A2>& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        template<class T2, class A2>
        mP_INLINE
        bool operator != ( const unique_ptr<T2, A2>& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * the address of the block; nullptr when it is empty.
         */
        mP_INLINE
        void *get() const
        {
            return( _data_p );
        }

        /*
         * how many elements the block holds.
         */
        mP_INLINE
        size_t elements() const
        {
            return( _elements );
        }

        /*
         * how many bytes the block holds: elements() times the size of one element.
         */
        mP_INLINE
        size_t length() const
        {
            return( _elements * (size_t) abs( _length ) );
        }

        /*
         * exchanges the blocks of first and second, with all they record.
         */
        friend void swap( unique_ptr& first, unique_ptr& second )
        {
            LockScheduler()
            {
                void   *swap_p = first. _data_p;
                first. _data_p = second._data_p;
                second._data_p = swap_p;

                size_t  swap     = first. _elements;
                first. _elements = second._elements;
                second._elements = swap;

                        swap   = first. _length;
                first. _length = second._length;
                second._length = swap;

                deallocator_t d = first. _d;
                first. _d       = second._d;
                second._d       = d;

                dtor_t  dtor = first. _dtor;
                first. _dtor = second._dtor;
                second._dtor = dtor;
            }
            UnlockScheduler();
        }

    protected:
        mutable void   *_data_p;
        mutable size_t  _elements;
        mutable int32_t _length;
        mutable dtor_t  _dtor;

    protected:
        template<bool DEALLOCATE, bool RESET = true>
        void restore() const
        {

            if constexpr ( DEALLOCATE )
            {
                this->_d( _data_p );
            }

            if constexpr ( RESET )
            {
                _data_p   = nullptr;
                _elements = 0;
                _length   = 0;
                _dtor     = nullptr;
                this->_d  = this->_myD;
            }

        }

        template<bool RESET = true>
        void release()
        {

            if( _data_p != nullptr )
            {
                uint8_t *obj_p = (uint8_t *) _data_p;
                int32_t  total = (int32_t) _elements * _length;     // will be negative for non-class types

                for( int32_t i = 0; i < total; i += _length )       // if total is negative, this loop won't run
                {
                    _dtor( &obj_p[i] );
                }

                restore<true, RESET>();
            }

        }

        mP_INLINE
        void claim( const unique_ptr& other )
        {
            _dtor           = other._dtor;
            _data_p         = other._data_p;
            _elements       = other._elements;
            _length         = other._length;
            this->_d        = other._d;

            other.restore<false>();
        }

        template<class T2, class A2>
        void claim( const unique_ptr<T2, A2>& other )
        {
            _dtor           = [] (const void * p ) { static_cast<const T2*>( p )->~T2(); };
            _data_p         = other._data_p;
            _elements       = other._elements;
            _length         = (int32_t) sizeof( T2 ); if constexpr ( std::is_trivially_destructible<T2>::value ) { _length = -_length; }
            this->_d        = other._d;
            other._data_p   = nullptr;
            other._elements = 0;
            other._d        = other._myD;
        }

        template<class T2, class A2>
        void claim( const unique_ptr<T2[], A2>& other )
        {
            _dtor           = [] (const void * p ) { static_cast<const T2*>( p )->~T2(); };
            _data_p         = other._data_p;
            _elements       = other._elements;
            _length         = (int32_t) sizeof( T2 ); if constexpr ( std::is_trivially_destructible<T2>::value ) { _length = -_length; }
            this->_d        = other._d;
            other._data_p   = nullptr;
            other._elements = 0;
            other._d        = other._myD;
        }

        template<class T2, class A2>
        friend class unique_ptr;
};

template<class T>
unique_ptr<T, void>::unique_ptr( const unique_ptr<void>& other )
{
    LockScheduler()
    {
        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        other.restore<false>();
    }
    UnlockScheduler();
}

template<class T>
const unique_ptr<T, void>& unique_ptr<T, void>::operator = ( const unique_ptr<void>& other )
{
    LockScheduler()
    {
        release();

        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        other.restore<false>();
    }
    UnlockScheduler();

    return( *this );
}

template<class T>
unique_ptr<T[], void>::unique_ptr( const unique_ptr<void>& other )
{
    LockScheduler()
    {
        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        other.restore<false>();
    }
    UnlockScheduler();
}

template<class T>
const unique_ptr<T[], void>& unique_ptr<T[], void>::operator = ( const unique_ptr<void>& other )
{
    LockScheduler()
    {
        release();

        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        other.restore<false>();
    }
    UnlockScheduler();

    return( *this );
}

/*
 * unique_ptr<T, A> - a unique_ptr that takes its memory from the policy A
 *
 * it is a unique_ptr<T> and brings only its constructors and assignments. it
 * keeps its policy, also when it takes over a block of another one: that block
 * goes back where it came from, and the next one comes from A.
 */
template<class T, class A>
class unique_ptr final: public unique_ptr<T, void>
{
    public:
        /*
         * creates an empty pointer.
         */
        unique_ptr()
        {
            this->setPolicy( &A::allocate, &A::deallocate );
        }

        /*
         * a new object from A, a copy of source.
         */
        unique_ptr( const T& source )
            : unique_ptr()
        {
            unique_ptr<T, void>::operator () ( source );
        }

        /*
         * as operator () ( args... ): a new object from A, constructed from args, a
         * copy of *p for a T *p, or the object of a pointer to a class derived from
         * T. a pointer to T, of any policy, and a carrier go to the constructors
         * below.
         */
        template<class... Args,
                 typename std::enable_if<
                     !( sizeof...(Args) == 1 &&
                        ( unique_ptr<T, void>::template is_same_carrier<typename std::decay<Args>::type>::value && ... ) )
                 >::type* = nullptr>
        unique_ptr( Args&&... args )
            : unique_ptr()
        {
            unique_ptr<T, void>::operator () ( std::forward<Args>( args )... );
        }

        /*
         * takes the object of other over; other is empty afterwards, as with
         * unique_ptr<T>.
         */
        unique_ptr( const unique_ptr& other )
            : unique_ptr()
        {
            unique_ptr<T, void>::operator () ( other );
        }

        unique_ptr( unique_ptr&& other )
            : unique_ptr( static_cast<const unique_ptr&>( other ) )
        {
        }

        /*
         * as above, from a pointer of another policy. explicit: a function that takes
         * a const unique_ptr<T, A>& would empty the pointer of its caller unseen.
         */
        template<class X, typename std::enable_if<std::is_base_of<unique_ptr<T, void>, X>::value, void>::type* = nullptr>
        explicit unique_ptr( const X& other )
            : unique_ptr()
        {
            unique_ptr<T, void>::operator () ( other );
        }

        /*
         * takes the object out of a carrier, as unique_ptr<T> does.
         */
        unique_ptr( const unique_ptr<void>& other )
            : unique_ptr()
        {
            unique_ptr<T, void>::operator = ( other );
        }

        /*
         * destroys and frees what it holds and takes over the object of other, which
         * is empty afterwards.
         */
        const unique_ptr& operator = ( const unique_ptr& other )
        {
            unique_ptr<T, void>::operator () ( other );
            return( *this );
        }

        const unique_ptr& operator = ( unique_ptr&& other )
        {
            unique_ptr<T, void>::operator () ( other );
            return( *this );
        }

        /*
         * as above, from a unique_ptr of any policy, to T or to a class derived from
         * T, and from a carrier. a template that takes only these: a value goes to
         * the constructors above and gets its memory from A.
         */
        template<class X, typename std::enable_if<smart::is_unique<X>::value, void>::type* = nullptr>
        const unique_ptr& operator = ( const X& other )
        {
            unique_ptr<T, void>::operator = ( other );
            return( *this );
        }

        /*
         * exchanges the objects, each with its deallocator; both keep their policy.
         */
        friend void swap( unique_ptr& first, unique_ptr& second )
        {
            swap( static_cast<unique_ptr<T, void>&>( first ), static_cast<unique_ptr<T, void>&>( second ) );
        }

};

/*
 * unique_ptr<T[], A> - the array form of the above: a unique_ptr<T[]> that takes
 * its memory from the policy A
 */
template<class T, class A>
class unique_ptr<T[], A> final: public unique_ptr<T[], void>
{
    public:
        /*
         * creates an empty array.
         */
        unique_ptr()
        {
            this->setPolicy( &A::allocate, &A::deallocate );
        }

        /*
         * an array of n elements from A, as operator () ( n ).
         */
        explicit unique_ptr( size_t n )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator () ( n );
        }

        /*
         * a copy of the n elements of source, or of the elements of a vector.
         */
        unique_ptr( const T source[], size_t n )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator () ( source, n );
        }

        unique_ptr( const std::vector<T>& source )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator () ( source.data(), source.size() );
        }

        /*
         * T = char only: a copy of a string with its terminator.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        unique_ptr( const char c[] )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator () ( c, std::strlen( c ) + 1 );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        unique_ptr( const std::string& s )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator () ( s.c_str(), s.length() + 1 );
        }

        /*
         * takes the array of other over; other is empty afterwards.
         */
        unique_ptr( const unique_ptr& other )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator () ( other );
        }

        unique_ptr( unique_ptr&& other )
            : unique_ptr( static_cast<const unique_ptr&>( other ) )
        {
        }

        /*
         * as above, from an array of another policy; explicit, as for unique_ptr<T, A>.
         */
        template<class X, typename std::enable_if<std::is_base_of<unique_ptr<T[], void>, X>::value, void>::type* = nullptr>
        explicit unique_ptr( const X& other )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator () ( other );
        }

        /*
         * takes the array out of a carrier, as unique_ptr<T[]> does.
         */
        unique_ptr( const unique_ptr<void>& other )
            : unique_ptr()
        {
            unique_ptr<T[], void>::operator = ( other );
        }

        /*
         * destroys and frees what it holds and takes over the array of other, which
         * is empty afterwards.
         */
        const unique_ptr& operator = ( const unique_ptr& other )
        {
            unique_ptr<T[], void>::operator () ( other );
            return( *this );
        }

        const unique_ptr& operator = ( unique_ptr&& other )
        {
            unique_ptr<T[], void>::operator () ( other );
            return( *this );
        }

        /*
         * as above, from an array of any policy and from a carrier.
         */
        template<class X, typename std::enable_if<smart::is_unique<X>::value, void>::type* = nullptr>
        const unique_ptr& operator = ( const X& other )
        {
            unique_ptr<T[], void>::operator = ( other );
            return( *this );
        }

        /*
         * a copy of the elements of a vector or, for T = char, of a string with its
         * terminator, in a new array from A.
         */
        const unique_ptr& operator = ( const std::vector<T>& v )
        {
            unique_ptr<T[], void>::operator = ( v );
            return( *this );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const unique_ptr& operator = ( const char c[] )
        {
            unique_ptr<T[], void>::operator = ( c );
            return( *this );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const unique_ptr& operator = ( const std::string& s )
        {
            unique_ptr<T[], void>::operator = ( s );
            return( *this );
        }

        /*
         * exchanges the arrays, each with its deallocator; both keep their policy.
         */
        friend void swap( unique_ptr& first, unique_ptr& second )
        {
            swap( static_cast<unique_ptr<T[], void>&>( first ), static_cast<unique_ptr<T[], void>&>( second ) );
        }

};

/*
 * unique_ptr p( x ) and unique_ptr p( &x ) without <...>: a pointer to the type of
 * x, of the default policy
 */
template<class T> unique_ptr( const T& )  -> unique_ptr<T>;
template<class T> unique_ptr( T * )       -> unique_ptr<T>;
template<class T> unique_ptr( const T * ) -> unique_ptr<T>;

/*
 * hands the object of p over to a new unique_ptr<T, A>; p is empty afterwards.
 * unchecked: the address is taken over as it is, and nothing tells whether p
 * holds a T. the block keeps the deallocator it came with; A is the policy the
 * new pointer allocates from later.
 */
template<class T, class A = void, class T2, class A2>
unique_ptr<T, A> unique_cast( const unique_ptr<T2, A2>& p )
{
    return( unique_ptr<T, A>( unique_ptr<void>( p ) ) );
}

/*
 * as above, for an array: unique_cast<T>( p ) gives a unique_ptr<T[], A>.
 * elements() is taken over as it is: with sizeof( T ) other than sizeof( T2 )
 * it no longer counts the T.
 */
template<class T, class A = void, class T2, class A2>
unique_ptr<T[], A> unique_cast( const unique_ptr<T2[], A2>& p )
{
    return( unique_ptr<T[], A>( unique_ptr<void>( p ) ) );
}

/*
 * shared_ptr
 *******************************************************************
 *
 * owners of one object T, allocated through the allocator policy A,
 * that share it: copying shares - the count goes up, both pointers hold
 * the same object, and the last owner that lets go destroys it and
 * frees its block. A supplies allocate and deallocate as static
 * members, A = void the global operator new and delete, which the
 * kernel routes to its heap. as with unique_ptr the block keeps the
 * deallocator it came with. a pointer built without arguments is empty;
 * operator () allocates and constructs. shared_ptr<T[], A> is the array
 * form, shared_ptr<void> the carrier for any of them. a pointer of
 * another policy, shared_ptr<T, A>, is a shared_ptr<T> and brings only its
 * constructors and assignments: code written for the default policy takes
 * a pointer of every policy.
 *
 * the count lives in mA::smart::base, in a counter of its own from the
 * global operator new - not from A. when that allocation fails it
 * writes through nullptr: running out of memory there is fatal.
 *
 * whatever changes a pointer or the count runs under the scheduler lock
 * (LockScheduler()): the constructors and the destructor of T, and
 * allocate and deallocate of A, are called inside it and must not wait.
 */
template<class T, class A = void>
class shared_ptr;

namespace smart
{
    /*
     * true for a shared_ptr of any type and policy, also for the carrier.
     */
    template<class X>
    struct is_shared: std::false_type { };

    template<class T, class A>
    struct is_shared<shared_ptr<T, A>>: std::true_type { };

};

template<class T>
class shared_ptr<T, void>: public mA::smart::base, public allocator<void>
{
    public:
        typedef T element_type;

    protected:
        /*
         * true for every shared_ptr with the SAME element type T, whatever its
         * allocator.
         *
         * the greedy variadic constructor below must not swallow its own
         * family. excluding only the injected-class-name still lets
         * shared_ptr<T, A2> through, and for a NON-CONST LVALUE the greedy
         * constructor then beats the purpose-built converting constructors:
         * both bind by identity, and the less cv-qualified binding wins. it
         * would then placement-new T from the smart pointer itself - which,
         * while operator bool was implicit, silently built a wrong object
         */
        template<class X>  struct is_same_carrier : std::is_same<X, shared_ptr<void>> { };
        template<class A2> struct is_same_carrier< shared_ptr<T, A2> > : std::true_type { };

    public:

        /*
         * an empty pointer, without object and counter; operator () allocates.
         */
        shared_ptr()
            : _data_p( nullptr ),
              _elements( 0 )
        {
        }

//        shared_ptr( bool allocate )
//        {
//
//            if( allocate )
//            {
//                operator() ();
//            }
//
//        }

        /*
         * a new object, a copy of *source_p, as operator () ( source_p ). source_p
         * is not taken over: shared_ptr<T> p( new T ) copies the object and loses
         * the one from new. a source_p that is nullptr gives an empty pointer.
         */
        shared_ptr( const T *source_p )
            : shared_ptr()
        {
            operator () ( source_p );
        }

        /*
         * as shared_ptr( const T *source_p ).
         */
        shared_ptr( T *source_p )
            : shared_ptr()
        {
            operator () ( const_cast<const T *>( source_p ) );
        }

        /*
         * a new object, a copy of source, as operator () ( source ).
         */
        shared_ptr( const T& source )
            : shared_ptr()
        {
            operator () ( source );
        }

        /*
         * a new object, constructed from args, as operator () ( args... ). one
         * argument that is a shared_ptr of the same T or a shared_ptr<void> goes to
         * the constructors that share it instead. a bare nullptr is an argument for
         * T as well: it goes to T( nullptr ), not to an empty pointer.
         */
        template<class... Args,
                 typename std::enable_if<
                     !( sizeof...(Args) == 1 &&
                        ( is_same_carrier<typename std::decay<Args>::type>::value && ... ) )
                 >::type* = nullptr>
        shared_ptr( Args&&... args )
            : shared_ptr()
        {
            operator () ( std::forward<Args>( args )... );
        }

        /*
         * shares the object of other: the count goes up, other keeps it.
         */
        shared_ptr( const shared_ptr& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * as shared_ptr( const shared_ptr& other ): it shares too, and other keeps
         * its share.
         */
        shared_ptr( shared_ptr&& other )
            : shared_ptr( static_cast<const shared_ptr&>( other ) )
        {
        }

        /*
         * shares the object of a pointer to a class T2 derived from T, as
         * shared_ptr( const shared_ptr& other ). T needs a virtual destructor, see
         * below, and must be the first base of T2: the address is taken over as
         * it is, not adjusted to the base.
         */
        /*
         * shared_ptr had no is_base_of constructor family AT ALL, so every
         * derived to base conversion went to the greedy variadic constructor,
         * in every value category. same reasoning as in unique_ptr, including
         * the !is_same guard
         */
        /*
         * CONVERTING TO A BASE: THE BASE NEEDS A VIRTUAL DESTRUCTOR
         *
         * these constructors and the matching assignments share the block as it
         * is, so the destination holds a shared_ptr<Base> and release()
         * destroys through the STATIC type - it calls _data_p->~T() with
         * T = Base.
         *
         * with a virtual ~Base that is correct and ~Derived runs. with a
         * NON-VIRTUAL ~Base the derived part is silently never destroyed.
         * measured: ~Base 1, ~Derived 0.
         *
         * carrying the real destructor along would cost one pointer on EVERY
         * shared_ptr in the system, converted or not, so it is deliberately not
         * done: the rule "a base you delete through needs a virtual
         * destructor" is the same one C++ has always had, and it is the
         * caller's to keep
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        shared_ptr( shared_ptr<T2, A2>& other )
            : shared_ptr( static_cast<const shared_ptr<T2, A2>&>( other ) )
        {
        }

        /*
         * as above, for a const lvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        shared_ptr( const shared_ptr<T2, A2>& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * as above, for an rvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        shared_ptr( shared_ptr<T2, A2>&& other )
            : shared_ptr( static_cast<const shared_ptr<T2, A2>&>( other ) )
        {
        }

        /*
         * shares the block of a shared_ptr<void> as a T: the count goes up, other
         * keeps its share. nothing is checked: other must hold a T. a T[] taken out
         * here compiles, and if this pointer is the last owner it destroys one
         * element instead of all.
         */
        shared_ptr( const shared_ptr<void>& other );

        /*
         * takes the object of a unique_ptr over, with its deallocator; other is
         * empty afterwards, and this is the only owner. an empty other gives an
         * empty pointer.
         */
        template<class A2>
        shared_ptr( unique_ptr<T, A2>& other )
        {
            LockScheduler()
            {

                if( other.transfer( _data_p, _elements, this->_d ); _data_p != nullptr )
                {
                    acquire();
                }

            }
            UnlockScheduler();
        }

        /*
         * as above: a const unique_ptr is emptied as well.
         */
        template<class A2>
        shared_ptr( const unique_ptr<T, A2>& other )
            : shared_ptr( const_cast<unique_ptr<T, A2>&>( other ) )
        {
        }

        /*
         * as above, for an rvalue.
         */
        template<class A2>
        shared_ptr( unique_ptr<T, A2>&& other )
            : shared_ptr( static_cast<unique_ptr<T, A2>&>( other ) )
        {
        }

        /*
         * shares the object of other and lets go of its own: the last owner of that
         * destroys it. other comes by value, so whatever converts to a shared_ptr
         * is taken too: p = x with a T x gives p a new object, and its other owners
         * keep the old one - *p = x writes into the shared one.
         */
        const shared_ptr& operator = ( shared_ptr other )
        {
            swap( *this, other );
            return( *this );
        }

        /*
         * as operator = ( shared_ptr other ), from a pointer to a class T2 derived
         * from T; as for the converting constructor, T needs a virtual destructor
         * and must be the first base of T2.
         */
        /*
         * the is_base_of assignment family was missing too. no non-const
         * lvalue overload is needed here: operator = has no greedy variadic
         * competitor, so a non-const lvalue binds to the const form
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        const shared_ptr& operator = ( const shared_ptr<T2, A2>& other )
        {
            return( operator = ( shared_ptr( other ) ) );
        }

        /*
         * as above, for an rvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        const shared_ptr& operator = ( shared_ptr<T2, A2>&& other )
        {
            return( operator = ( shared_ptr( other ) ) );
        }

        /*
         * lets go of its object, then as
         * shared_ptr( const shared_ptr<void>& other ).
         */
        const shared_ptr& operator = ( const shared_ptr<void>& other );

        /*
         * lets go of its object and takes the object of a unique_ptr over, as
         * shared_ptr( unique_ptr<T, A2>& other ); other is empty afterwards.
         */
        template<class A2>
        const shared_ptr& operator = ( unique_ptr<T, A2>& other )
        {
            LockScheduler()
            {
                release();

                if( other.transfer( _data_p, _elements, this->_d ); _data_p != nullptr )
                {
                    acquire();
                }

            }
            UnlockScheduler();

            return( *this );
        }

        /*
         * as reset(): lets go of the object; the last owner destroys it and frees
         * its block.
         */
        ~shared_ptr()
        {
            reset();
        }

        /*
         * as operator () ( shared_ptr source ), from a pointer to a class T2
         * derived from T; as for the converting constructor, T needs a virtual
         * destructor and must be the first base of T2.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        mP_INLINE
        T *operator () ( const shared_ptr<T2, A2>& source )
        {
            return( operator () ( shared_ptr( source ) ) );
        }

        /*
         * as above, for a non-const lvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        mP_INLINE
        T *operator () ( shared_ptr<T2, A2>& source )
        {
            return( operator () ( shared_ptr( source ) ) );
        }

        /*
         * as above, for an rvalue.
         */
        template<class T2, class A2, typename std::enable_if<std::is_base_of<T, T2>::value && !std::is_same<T, T2>::value, void>::type* = nullptr>
        mP_INLINE
        T *operator () ( shared_ptr<T2, A2>&& source )
        {
            return( operator () ( shared_ptr( source ) ) );
        }

        /*
         * lets go of its object - the last owner destroys it - and gives the
         * pointer a new object of its own, constructed from args, with a count of
         * 1; returns its address. other owners keep the old object. with no args a
         * trivially default constructible T is left uninitialised.
         *   the object  OK
         *   nullptr     the allocation failed; the pointer is empty
         * when it was the last owner, args must not refer to the old object: that
         * is destroyed first.
         */
        template<class... Args,
                 typename std::enable_if<
                     !( sizeof...(Args) == 1 &&
                        ( is_same_carrier<typename std::decay<Args>::type>::value && ... ) )
                 >::type* = nullptr>
        T *operator () ( Args&&... args )
        {
            T *p = nullptr;

            LockScheduler()
            {
                release();

                if( p = (T *) this->_a( sizeof( T ) ); p != nullptr )
                {
                    acquire();

                    _data_p   = p;
                    _elements = 1;

                    if constexpr ( ( sizeof...( Args ) != 0 ) || !std::is_trivially_default_constructible<T>::value )
                    {
                        new( p ) T( std::forward<Args>( args )... );
                    }

                }

            }
            UnlockScheduler();

            return( p );
        }

        /*
         * as above, the new object a copy of source.
         */
        T *operator () ( const T& source )
        {
            T *p = nullptr;

            LockScheduler()
            {
                release();

                if( p = (T *) this->_a( sizeof( T ) ); p != nullptr )
                {
                    acquire();

                    _data_p   = p;
                    _elements = 1;

                    new( p ) T( source );
                }

            }
            UnlockScheduler();

            return( p );
        }

        /*
         * as operator () ( *source_p ): a new object, a copy of *source_p, and
         * source_p is not taken over. nullptr lets go of the object, as reset(),
         * and returns nullptr.
         */
        mP_INLINE
        T *operator () ( const T *source_p )
        {

            if( source_p == nullptr )
            {
                reset(); return( nullptr );
            }

            return( operator () ( *source_p ) );
        }

        /*
         * as above.
         */
        mP_INLINE
        T *operator () ( T *source_p )
        {
            return( operator () ( const_cast<const T *>( source_p ) ) );
        }

        /*
         * shares the object of source and lets go of its own, as operator =;
         * returns the address it holds now.
         */
        mP_INLINE
        T *operator () ( shared_ptr source )
        {
            swap( *this, source );
            return( _data_p );
        }

        /*
         * gives it an object of its own, a copy of *source, as
         * operator () ( source.get() ) - also when both share the same object;
         * source and the other owners of the old object keep theirs. an empty
         * source lets go of the object; with itself nothing happens.
         */
        mP_INLINE
        void copy( const shared_ptr& source )
        {

            if( this != &source )
            {
                operator () ( source.get() );
            }

        }

        /*
         * as copy( const shared_ptr& source ), from a unique_ptr of any policy;
         * source keeps its object.
         */
        /*
         * without this, the unique_ptr reaches copy( const shared_ptr& ) through
         * a temporary shared_ptr that takes its object over and destroys it
         */
        template<class A2>
        mP_INLINE
        void copy( const unique_ptr<T, A2>& source )
        {
            operator () ( source.get() );
        }

        /*
         * lets go of the object: the count goes down, and the last owner destroys
         * it and gives its block back through the deallocator that came with it.
         * the pointer is empty then.
         */
        mP_INLINE
        void reset()
        {
            LockScheduler()
            {
                release();
            }
            UnlockScheduler();
        }

        /*
         * compares the objects, with operator == of T: true when both are empty, or
         * both hold an object and the two are equal - two pointers that share one
         * object as well. == and != compare the addresses instead.
         */
        bool equals( const shared_ptr& source ) const
        {
            bool equal;

            if( equal = ( _elements == source._elements ); equal )
            {

                if( _elements != 0 )
                {
                    equal = ( *_data_p == *source._data_p );
                }

            }

            return( equal );
        }

        /*
         * true when it holds an object equal to source; false when it is empty.
         */
        bool equals( const T& source ) const
        {
            bool equal;

            if( equal = ( _elements != 0 ); equal )
            {
                equal = ( *_data_p == source );
            }

            return( equal );
        }

        /*
         * as equals( *source_p ); a source_p that is nullptr equals an empty
         * pointer.
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        bool equals( const U *source_p ) const
        {
            bool equal;

            if( source_p == nullptr )
            {
                equal = ( _data_p == nullptr );
            }
            else
            {
                equal = equals( *source_p );
            }

            return( equal );
        }

        /*
         * as equals( const shared_ptr& source ), for a unique_ptr of any policy;
         * source is not touched.
         */
        /*
         * without this, the unique_ptr reaches equals( const shared_ptr& )
         * through a temporary shared_ptr that takes its object over and destroys
         * it
         */
        template<class A2>
        bool equals( const unique_ptr<T, A2>& source ) const
        {
            bool equal;

            if( equal = ( _elements == source.elements() ); equal )
            {

                if( _elements != 0 )
                {
                    equal = ( *_data_p == *source.get() );
                }

            }

            return( equal );
        }

        /*
         * true when it holds an object, false when it is empty.
         */
        /*
         * explicit: without it the integral promotion that follows makes
         * p > 0, p + 1, int n = p and switch( p ) compile silently.
         * if( p ) and !p still work - those are contextual conversions
         */
        mP_INLINE
        explicit operator bool() const
        {
            return( base::count() != 0 );
        }

        // reference counter operations :
        /*
         * true when no other pointer shares its object - also when it is empty.
         */
        mP_INLINE
        bool unique() const
        {
            return( base::count() <= 1 );
        }

        /*
         * how many pointers share its object, this one too; 0 when it is empty.
         */
        mP_INLINE
        size_t count() const
        {
            return( base::count() );
        }

        // underlying pointer operations :
        /*
         * the address of the object; nullptr when it is empty.
         */
        mP_INLINE
        explicit operator T* () const
        {
            return( _data_p );
        }

        /*
         * the object; the pointer must not be empty.
         */
        mP_INLINE
        T& operator * () const
        {
            return( *_data_p );
        }

        /*
         * the address of the object, for access to its members.
         */
        mP_INLINE
        T *operator -> () const
        {
            return( _data_p );
        }

        /*
         * true when the address it holds is p; == nullptr is true when it is empty.
         */
        mP_INLINE
        bool operator == ( const void *p ) const
        {
            return( _data_p == p );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const void *p ) const
        {
            return( _data_p != p );
        }

        /*
         * compares the addresses, not the objects - equals() compares those. two
         * pointers are equal when they share one object, or both are empty.
         */
        mP_INLINE
        bool operator == ( const shared_ptr& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const shared_ptr& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * as == above, for a unique_ptr of any policy: true when it holds the same
         * address. p is not touched.
         */
        /*
         * without these two, the unique_ptr reaches == ( const shared_ptr& )
         * through a temporary shared_ptr that takes its object over and destroys
         * it
         */
        template<class A2>
        mP_INLINE
        bool operator == ( const unique_ptr<T, A2>& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        template<class A2>
        mP_INLINE
        bool operator != ( const unique_ptr<T, A2>& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * the address of the object; nullptr when it is empty.
         */
        mP_INLINE
        T *get() const
        {
            return( _data_p );
        }

        /*
         * how many T it holds: 1, or 0 when it is empty.
         */
        mP_INLINE
        size_t elements() const
        {
            return( _elements );
        }

        /*
         * how many bytes it holds: elements() * sizeof( T ).
         */
        mP_INLINE
        size_t length() const
        {
            return( _elements * sizeof( T ) );
        }

        /*
         * exchanges the objects of first and second, with their counters and
         * deallocators; the counts stay as they are.
         */
        friend void swap( shared_ptr& first, shared_ptr& second )
        {

            LockScheduler()
            {
                first.swapCounter( second );

                T      *swap_p = first._data_p;
                first. _data_p = second._data_p;
                second._data_p = swap_p;

                size_t  swap     = first._elements;
                first. _elements = second._elements;
                second._elements = swap;

                deallocator_t d = first. _d;
                first. _d       = second._d;
                second._d       = d;
            }
            UnlockScheduler();
        }

    protected:
        T      *_data_p;
        size_t  _elements;

    protected:
        mP_INLINE
        void release()
        {

            if( base::release() )
            {

                if constexpr ( !std::is_trivially_destructible<T>::value )
                {
                    _data_p->~T();
                }

                this->_d( _data_p );
            }

            _data_p   = nullptr;
            _elements = 0;
            this->_d  = this->_myD;
        }

        mP_INLINE
        void claim( const shared_ptr& other )
        {
            _data_p   = other._data_p;
            _elements = other._elements;
            this->_d  = other._d;

            base::claim( other );
        }

        /*
         * the same from a pointer to a class T2 derived from T.
         */
        template<class T2, class A2>
        mP_INLINE
        void claim( const shared_ptr<T2, A2>& other )
        {
            _data_p   = other._data_p;
            _elements = other._elements;
            this->_d  = other._d;

            base::claim( other );
        }

        template<class T2, class A2>
        friend class shared_ptr;
};

/*
 * shared_ptr<T[], A> - owners of an array of T that knows its element count
 *
 * as shared_ptr<T, A>, for n elements of T: copying shares, the last owner
 * destroys the elements and frees the block, and whatever changes a pointer
 * runs under the scheduler lock. elements() counts the T, length() the
 * bytes. a new array of a trivially default constructible T is left
 * uninitialised; unlike unique_ptr<T[], A> there is no operator () ( n, true ).
 * for T = char there are a constructor and an assignment from a C string and
 * from a std::string, which copy the terminator along, and strlen() and
 * ToString().
 */
template<class T>
class shared_ptr<T[], void>: public mA::smart::base, public allocator<void>
{
    public:
        typedef T element_type;

        /*
         * an empty array, without block and counter.
         */
        shared_ptr()
            : _data_p( nullptr ),
              _elements( 0 )
        {
        }

        /*
         * an array of n elements, as operator () ( n ); n 0 gives an empty array.
         */
        explicit shared_ptr( size_t n )
            : shared_ptr()
        {
            operator () ( n );
        }

        /*
         * an array of n elements, copies of source[0] to source[n - 1], as
         * operator () ( source, n ).
         */
        shared_ptr( const T source[], size_t n )
            : shared_ptr()
        {
            operator () ( source, n );
        }

        /*
         * an array of copies of the elements of source; an empty source gives an
         * empty array.
         */
        shared_ptr( const std::vector<T>& source )
            : shared_ptr()
        {
            operator () ( source.data(), source.size() );
        }

        /*
         * shares the array of other: the count goes up, other keeps it.
         */
        shared_ptr( const shared_ptr& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * as shared_ptr( const shared_ptr& other ): it shares too, and other keeps
         * its share.
         */
        shared_ptr( shared_ptr&& other )
            : shared_ptr( static_cast<const shared_ptr&>( other ) )
        {
        }

        /*
         * shares the block of a shared_ptr<void> as an array: the count goes up,
         * other keeps its share. nothing is checked: other must hold an array of
         * T, or one T.
         */
        shared_ptr( const shared_ptr<void>& other );

        /*
         * takes the array of a unique_ptr over, with its deallocator; other is
         * empty afterwards, and this is the only owner. an empty other gives an
         * empty array.
         */
        template<class A2>
        shared_ptr( unique_ptr<T[], A2>& other )
        {
            LockScheduler()
            {

                if( other.transfer( _data_p, _elements, this->_d ); _data_p != nullptr )
                {
                    acquire();
                }

            }
            UnlockScheduler();
        }

        /*
         * as above: a const unique_ptr is emptied as well.
         */
        template<class A2>
        shared_ptr( const unique_ptr<T[], A2>& other )
            : shared_ptr( const_cast<unique_ptr<T[], A2>&>( other ) )
        {
        }

        /*
         * as above, for an rvalue.
         */
        template<class A2>
        shared_ptr( unique_ptr<T[], A2>&& other )
            : shared_ptr( static_cast<unique_ptr<T[], A2>&>( other ) )
        {
        }

        /*
         * T = char only: a copy of the C string c with its terminator, the only
         * owner; elements() is strlen( c ) + 1. c must not be nullptr. when the
         * allocation fails the array is empty.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        shared_ptr( const char c[] )
            : shared_ptr()
        {
            size_t n = std::strlen( c ) + 1;

            LockScheduler()
            {

                if( _data_p = (T *) this->_a( n * sizeof( T ) ); _data_p != nullptr )
                {
                    acquire();
                    _elements = n;
                    memcpy( _data_p, c, n );
                }

            }
            UnlockScheduler();
        }

        /*
         * as above, from s: s.length() + 1 elements, the terminator included.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        shared_ptr( const std::string& s )
            : shared_ptr()
        {
            uint32_t n = s.length() + 1;

            LockScheduler()
            {

                if( _data_p = (T *) this->_a( n * sizeof( T ) ); _data_p != nullptr )
                {
                    acquire();
                    _elements = n;
                    memcpy( _data_p, s.c_str(), n );
                }

            }
            UnlockScheduler();
        }

        /*
         * shares the array of other and lets go of its own: the last owner of that
         * destroys it.
         */
        const shared_ptr& operator = ( shared_ptr other )
        {
            swap( *this, other );
            return( *this );
        }

        /*
         * lets go of its array, then as
         * shared_ptr( const shared_ptr<void>& other ).
         */
        const shared_ptr& operator = ( const shared_ptr<void>& other );

        /*
         * lets go of its array and takes the array of a unique_ptr over, as
         * shared_ptr( unique_ptr<T[], A2>& other ); other is empty afterwards.
         */
        template<class A2>
        const shared_ptr& operator = ( unique_ptr<T[], A2>& other )
        {
            LockScheduler()
            {
                release();

                if( other.transfer( _data_p, _elements, this->_d ); _data_p != nullptr )
                {
                    acquire();
                }

            }
            UnlockScheduler();

            return( *this );
        }

        /*
         * T = char only: lets go of its array and holds a new one, a copy of the C
         * string c with its terminator, as operator () ( c, strlen( c ) + 1 ).
         * c must not be nullptr, nor point into its array when it is the last
         * owner.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const shared_ptr& operator = ( const char c[] )
        {
            operator () ( c, std::strlen( c ) + 1 );    // include 0-terminator
            return( *this );
        }

        /*
         * as above, from s with the terminator.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const shared_ptr& operator = ( const std::string& s )
        {
            operator () ( s.c_str(), s.length() + 1 );  // include 0-terminator
            return( *this );
        }

        /*
         * lets go of its array and holds a new one, copies of the elements of v, as
         * operator () ( v.data(), v.size() ); an empty v leaves it empty.
         */
        const shared_ptr& operator = ( const std::vector<T>& v )
        {
            operator () ( v.data(), v.size() );
            return( *this );
        }

        /*
         * as reset(): lets go of the array; the last owner destroys the elements
         * and frees the block.
         */
        ~shared_ptr()
        {
            reset();
        }

        /*
         * lets go of its array - the last owner destroys it - and gives the pointer
         * a new one of n elements, with a count of 1; returns its address. every
         * element is built with T(), but a trivially default constructible T is
         * left uninitialised. without n it is one element.
         *   the array  OK
         *   nullptr    n is 0, or the allocation failed; the array is empty then
         */
        T *operator () ( size_t n = 1 )
        {
            T *p = nullptr;

            LockScheduler()
            {
                release();

                if( n != 0 )
                {

                    if( p = (T *) this->_a( n * sizeof( T ) ); p != nullptr )
                    {
                        acquire();

                        _data_p   = p;
                        _elements = n;

                        if constexpr ( !std::is_trivially_default_constructible<T>::value )
                        {
                            T *obj_p = &p[n];

                            do
                            {
                                --obj_p; new( obj_p ) T();
                            }
                            while( obj_p != p );

                        }

                    }

                }

            }
            UnlockScheduler();

            return( p );
        }

        /*
         * as above, the n elements copies of source[0] to source[n - 1]: memcpy for
         * a trivially copyable T, the copy constructor otherwise. when it was the
         * last owner, source must not point into the old array: that is freed
         * first.
         */
        T *operator () ( const T source[], size_t n )
        {
            T *p = nullptr;

            LockScheduler()
            {
                release();

                if( n != 0 )
                {

                    if( p = (T *) this->_a( n * sizeof( T ) ); p != nullptr )
                    {
                        acquire();

                        _data_p   = p;
                        _elements = n;

                        if constexpr ( std::is_trivially_copyable<T>::value )
                        {
                            memcpy( p, source, n * sizeof( T ) );
                        }
                        else
                        {

                            do
                            {
                                --n; new( &p[n] ) T( source[n] );
                            }
                            while( n != 0 );

                        }

                    }

                }

            }
            UnlockScheduler();

            return( p );
        }

        /*
         * as operator () ( shared_ptr source ), with a copy of the elements of a
         * vector, or for T = char of a string with its terminator, in a new array
         * from the policy of this one.
         */
        T *operator () ( const std::vector<T>& source )
        {
            return( operator () ( make( source.data(), source.size() ) ) );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        T *operator () ( const char c[] )
        {
            return( operator () ( make( c, std::strlen( c ) + 1 ) ) );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        T *operator () ( const std::string& s )
        {
            return( operator () ( make( s.c_str(), s.length() + 1 ) ) );
        }

        /*
         * shares the array of source and lets go of its own, as operator =;
         * returns the address it holds now.
         */
        mP_INLINE
        T *operator () ( shared_ptr source )
        {
            swap( *this, source );
            return( _data_p );
        }

        /*
         * gives it an array of its own, copied from source, as
         * operator () ( source.get(), source.elements() ) - also when both share
         * the same array. an empty source lets go of the array; with itself
         * nothing happens.
         */
        mP_INLINE
        void copy( const shared_ptr& source )
        {

            if( this != &source )
            {
                operator () ( source.get(), source.elements() );
            }

        }

        /*
         * as copy( const shared_ptr& source ), from a unique_ptr of any policy;
         * source keeps its array.
         */
        /*
         * without this, the unique_ptr reaches copy( const shared_ptr& ) through
         * a temporary shared_ptr that takes its array over and destroys it
         */
        template<class A2>
        mP_INLINE
        void copy( const unique_ptr<T[], A2>& source )
        {
            operator () ( source.get(), source.elements() );
        }

        /*
         * lets go of the array: the count goes down, and the last owner destroys
         * the elements, the last first, and gives the block back through its
         * deallocator. the array is empty then.
         */
        mP_INLINE
        void reset()
        {
            LockScheduler()
            {
                release();
            }
            UnlockScheduler();
        }

        /*
         * compares the elements, with operator == of T: true when both hold the
         * same number of elements and these are equal one by one - two empty arrays
         * and two pointers that share one array as well. == and != compare the
         * addresses instead.
         */
        bool equals( const shared_ptr& source ) const
        {
            bool equal;

            if( equal = ( _elements == source._elements ); equal )
            {

                for( uint32_t i = 0; ( i < _elements ) && ( equal ); ++i )
                {
                    equal = ( _data_p[i] == source._data_p[i] );
                }

            }

            return( equal );
        }

        /*
         * true when it holds at least n elements and the first n equal source[0]
         * to source[n - 1]: it compares the beginning, the array may hold more. n 0
         * is always true, also for an empty array.
         */
        bool equals( const T source[], size_t n ) const
        {
            bool equal;

            if( equal = ( _elements >= n ); equal )
            {

                for( uint32_t i = 0; ( i < n ) && ( equal ); ++i )
                {
                    equal = ( _data_p[i] == source[i] );
                }

            }

            return( equal );
        }

        /*
         * as equals( const shared_ptr& source ), for a unique_ptr of any policy;
         * source is not touched.
         */
        /*
         * without this, the unique_ptr reaches equals( const shared_ptr& )
         * through a temporary shared_ptr that takes its array over and destroys
         * it
         */
        template<class A2>
        bool equals( const unique_ptr<T[], A2>& source ) const
        {
            bool equal;

            if( equal = ( _elements == source.elements() ); equal )
            {

                for( uint32_t i = 0; ( i < _elements ) && ( equal ); ++i )
                {
                    equal = ( _data_p[i] == source.get()[i] );
                }

            }

            return( equal );
        }

        /*
         * element idx, as a reference to write through; idx is not checked against
         * elements().
         */
        // index operations
        //
        // Note: the const overload returns T BY VALUE (not by reference).
        // This mirrors the unique_ptr<T[]> interface for consistency. A
        // reference obtained from a shared_ptr could outlive the last
        // shared owner; the by-value copy is always safe to use.
        //
        // The non-const overload returns T& as usual for in-place writes.
        mP_INLINE
        T& operator [] ( size_t idx )
        {
            return( _data_p[idx] );
        }

        /*
         * a copy of element idx - by value, see above; idx is not checked.
         */
        mP_INLINE
        T  operator [] ( size_t idx ) const
        {
            return( _data_p[idx] );
        }

        /*
         * true when it holds elements, false when it is empty.
         */
        /*
         * explicit: without it the integral promotion that follows makes
         * p > 0, p + 1, int n = p and switch( p ) compile silently.
         * if( p ) and !p still work - those are contextual conversions
         */
        mP_INLINE
        explicit operator bool() const
        {
            return( base::count() != 0 );
        }

        /*
         * a std::vector of copies of the elements, implicitly; its memory comes
         * from the allocator of the vector, not from A.
         */
        mP_INLINE
        operator std::vector<T> () const
        {
            return( std::vector<T>( _data_p, _data_p + _elements ) );
        }

        /*
         * T = char only: as ToString(), implicitly.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        operator std::string () const
        {
            return( ToString() );
        }

        // reference counter operations :
        /*
         * true when no other pointer shares its array - also when it is empty.
         */
        mP_INLINE
        bool unique() const
        {
            return( base::count() <= 1 );
        }

        /*
         * how many pointers share its array, this one too; 0 when it is empty.
         */
        mP_INLINE
        size_t count() const
        {
            return( base::count() );
        }

        // underlying pointer operations :
        /*
         * the address of the first element; nullptr when it is empty.
         */
        mP_INLINE
        explicit operator T* () const
        {
            return( _data_p );
        }

        /*
         * the first element; the array must not be empty.
         */
        mP_INLINE
        T& operator * () const
        {
            return( *_data_p );
        }

        /*
         * the address of the first element, for access to its members.
         */
        mP_INLINE
        T *operator -> () const
        {
            return( _data_p );
        }

        /*
         * true when the address it holds is p; == nullptr is true when it is empty.
         */
        mP_INLINE
        bool operator == ( const void *p ) const
        {
            return( _data_p == p );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const void *p ) const
        {
            return( _data_p != p );
        }

        /*
         * compares the addresses, not the elements - equals() compares those.
         */
        mP_INLINE
        bool operator == ( const shared_ptr& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const shared_ptr& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * as == above, for a unique_ptr of any policy: true when it holds the same
         * address. p is not touched.
         */
        /*
         * without these two, the unique_ptr reaches == ( const shared_ptr& )
         * through a temporary shared_ptr that takes its array over and destroys
         * it
         */
        template<class A2>
        mP_INLINE
        bool operator == ( const unique_ptr<T[], A2>& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        template<class A2>
        mP_INLINE
        bool operator != ( const unique_ptr<T[], A2>& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * the address of the first element; nullptr when it is empty.
         */
        mP_INLINE
        T *get() const
        {
            return( _data_p );
        }

        /*
         * how many elements it holds; 0 when it is empty.
         */
        mP_INLINE
        size_t elements() const
        {
            return( _elements );
        }

        /*
         * how many bytes it holds: elements() * sizeof( T ).
         */
        mP_INLINE
        size_t length() const
        {
            return( _elements * sizeof( T ) );
        }

        /*
         * a std::vector of copies of the elements, as the conversion above.
         */
        mP_INLINE
        std::vector<T> ToVector() const
        {
            return( std::vector<T>( _data_p, _data_p + _elements ) );
        }

        /*
         * T = char only: a std::string of the strlen() characters before the first
         * 0; empty for an empty array.
         */
        template<class Q = T>
        typename std::enable_if<std::is_same<Q, char>::value, std::string>::type
        /*std::string*/ ToString() const
        {
            return( std::string( _data_p, strlen() ) );
        }

        /*
         * T = char only: how many characters come before the first 0, elements()
         * when there is none; 0 for an empty array. elements() and length() count
         * the whole buffer instead.
         */
        template<class Q = T>
        typename std::enable_if<std::is_same<Q, char>::value, size_t>::type
        /*size_t*/ strlen() const
        {

            if( _elements > 0 )
            {
                /*
                 * memchr instead of strnlen, see unique_ptr<T[]>::strlen()
                 */
                const char *end_p = (const char *) ::memchr( _data_p, 0, _elements );

                return( ( end_p != nullptr ) ? (size_t) ( end_p - _data_p ) : (size_t) _elements );
            }

            return( 0 );
        }

        /*
         * exchanges the arrays of first and second, with their counters, element
         * counts and deallocators; the counts of owners stay as they are.
         */
        friend void swap( shared_ptr& first, shared_ptr& second )
        {

            LockScheduler()
            {
                first.swapCounter( second );

                T      *swap_p = first._data_p;
                first. _data_p = second._data_p;
                second._data_p = swap_p;

                size_t  swap     = first._elements;
                first. _elements = second._elements;
                second._elements = swap;

                deallocator_t d = first. _d;
                first. _d       = second._d;
                second._d       = d;
            }
            UnlockScheduler();
        }

    protected:
        T      *_data_p;
        size_t  _elements;

    protected:
        mP_INLINE
        void release()
        {

            if( base::release() )
            {

                if constexpr ( !std::is_trivially_destructible<T>::value )
                {
                    T *obj_p = &_data_p[_elements];

                    do
                    {
                        --obj_p; obj_p->~T();
                    }
                    while( obj_p != _data_p );

                }

                this->_d( _data_p );
            }

            _data_p   = nullptr;
            _elements = 0;
            this->_d  = this->_myD;
        }

        mP_INLINE
        void claim( const shared_ptr& other )
        {
            _data_p   = other._data_p;
            _elements = other._elements;
            this->_d  = other._d;

            base::claim( other );
        }

        /*
         * a new array with a copy of the n elements of source, from the policy of
         * this one.
         */
        shared_ptr make( const T source[], size_t n ) const
        {
            shared_ptr array;

            array.setPolicy( this->_a, this->_myD );
            array( source, n );

            return( array );
        }

        friend class shared_ptr<void>;
};

/*
 * shared_ptr<void> — type-erased generic container with reference counting
 *******************************************************************
 *
 * owners that share one block, as shared_ptr<T, A>: copying shares, and
 * whatever changes a carrier or the count runs under the scheduler
 * lock. it allocates no block of its own: a typed pointer goes in
 * through the explicit constructors or operator =, a unique_ptr<void>
 * is taken over, and a typed pointer shares the block back out through
 * its constructor or operator =.
 *
 * PURPOSE:
 * Generic container that can hold a shared_ptr<T> of any type T.
 * Intended for use cases like heterogeneous queues or generic
 * object pools where type erasure is required but RTTI is not
 * available, and where multiple owners need to share the object.
 *
 * HOW TYPE ERASURE WORKS:
 * When a shared_ptr<T2> is claimed, a captureless lambda that
 * calls T2's destructor is stored as function pointer in _dtor.
 * This preserves destruction semantics across the type erasure
 * step without relying on RTTI or virtual functions. The reference
 * count is managed by mA::smart::base and tracks all co-owners
 * regardless of whether they see the object through shared_ptr<T>
 * or shared_ptr<void>.
 *
 * The _length member carries additional information:
 *   positive  -> sizeof(T2), with non-trivial destructor to call
 *   negative  -> sizeof(T2), with trivial destructor (skip loop)
 *   zero      -> empty container
 *
 * CONTRACT:
 * The user is responsible for only casting/extracting the pointer
 * back to a type compatible with the one originally stored. There
 * are no runtime checks. Mis-use leads to undefined behavior.
 *
 * LIMITATION:
 * Polymorphic storage via a base class pointer will only invoke
 * the destructor of the static type seen at claim<T2> time. For
 * proper polymorphic destruction the base class must have a
 * virtual destructor AND the stored type must be the base class.
 * In general: store the concrete type, not a base class pointer.
 *
 * PRACTICE:
 * Keep the round trip in ONE place. Nothing records what went in,
 * so the only thing that makes an extraction correct is the
 * matching insertion - and that pairing can only be checked if a
 * reader sees both at once. A carrier filled in one module and
 * emptied in another is a contract with nobody to read it.
 *
 * The silent case to watch for: an array shared_ptr holding n
 * elements, extracted as a scalar shared_ptr, compiles cleanly
 * and then runs ONE destructor instead of n. "compatible type"
 * above includes the array versus scalar distinction, and
 * nothing will remind you.
 */
template<>
class shared_ptr<void> final: public mA::smart::base, public allocator<void>
{
    public:
        using dtor_t = void (*) ( const void * );

    public:
        /*
         * an empty carrier.
         */
        shared_ptr()
            : _data_p  ( nullptr ),
              _elements( 0 ),
              _length  ( 0 ),
              _dtor    ( nullptr )
        {
        }

        /*
         * shares the block of other, with all it records: the count goes up, other
         * keeps it.
         */
        shared_ptr( const shared_ptr& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * as shared_ptr( const shared_ptr& other ): it shares too, and other keeps
         * its share.
         */
        shared_ptr( shared_ptr&& other )
            : shared_ptr( static_cast<const shared_ptr&>( other ) )
        {
        }

        /*
         * shares the object of a typed pointer and records the destructor and the
         * size of T2, so it is destroyed right when a carrier is its last owner:
         * the count goes up, other keeps its share. the constructor is explicit:
         * shared_ptr<void> v( p ), or v = p.
         */
        template<class T2, class A2>
        explicit shared_ptr( const shared_ptr<T2, A2>& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * as above, for an array: records the destructor and the size of one T2,
         * so every element is destroyed.
         */
        template<class T2, class A2>
        explicit shared_ptr( const shared_ptr<T2[], A2>& other )
        {
            LockScheduler()
            {
                claim( other );
            }
            UnlockScheduler();
        }

        /*
         * takes the block of a unique_ptr<void> over, with all it records; other
         * is empty afterwards, and this is the only owner. an empty other gives an
         * empty carrier.
         */
        template<class A2>
        shared_ptr( unique_ptr<void, A2>& other )
        {
            LockScheduler()
            {

                if( other.transfer( _data_p, _elements, this->_d, _dtor, _length ); _data_p != nullptr )
                {
                    acquire();
                }

            }
            UnlockScheduler();
        }

        /*
         * lets go of its block - the last owner destroys it - and shares the block
         * of other. with itself nothing changes.
         */
        const shared_ptr& operator = ( const shared_ptr& other )
        {

            if( this != &other )
            {
                LockScheduler()
                {
                    release<false>();
                    claim( other );
                }
                UnlockScheduler();
            }

            return( *this );
        }

        /*
         * lets go of its block and shares the object of a typed pointer, as the
         * constructor above.
         */
        template<class T2, class A2>
        const shared_ptr& operator = ( const shared_ptr<T2, A2>& other )
        {
            LockScheduler()
            {
                release<false>();
                claim( other );
            }
            UnlockScheduler();

            return( *this );
        }

        /*
         * as above, for an array.
         */
        template<class T2, class A2>
        const shared_ptr& operator = ( const shared_ptr<T2[], A2>& other )
        {
            LockScheduler()
            {
                release<false>();
                claim( other );
            }
            UnlockScheduler();

            return( *this );
        }

        /*
         * lets go of its block and takes the block of a unique_ptr<void> over, as
         * the constructor above; other is empty afterwards.
         */
        template<class A2>
        const shared_ptr& operator = ( unique_ptr<void, A2>& other )
        {
            LockScheduler()
            {
                release();

                if( other.transfer( _data_p, _elements, this->_d, _dtor, _length ); _data_p != nullptr )
                {
                    acquire();
                }

            }
            UnlockScheduler();

            return( *this );
        }

        /*
         * as reset().
         */
        ~shared_ptr()
        {
            reset();
        }

        /*
         * lets go of the block: the count goes down, and when it was the last owner
         * it destroys every element through the recorded destructor and gives the
         * block back through its deallocator. the carrier is empty then.
         */
        mP_INLINE
        void reset()
        {
            LockScheduler()
            {
                release();
            }
            UnlockScheduler();
        }

        /*
         * true when it holds a block, false when it is empty.
         */
        /*
         * explicit: without it the integral promotion that follows makes
         * p > 0, p + 1, int n = p and switch( p ) compile silently.
         * if( p ) and !p still work - those are contextual conversions
         */
        mP_INLINE
        explicit operator bool() const
        {
            return( base::count() != 0 );
        }

        // reference counter operations :
        /*
         * true when no other pointer shares its block - also when it is empty.
         */
        mP_INLINE
        bool unique() const
        {
            return( base::count() <= 1 );
        }

        /*
         * how many pointers share its block, typed ones too; 0 when it is empty.
         */
        mP_INLINE
        size_t count() const
        {
            return( base::count() );
        }

        // underlying pointer operations :
        /*
         * the address of the block; nullptr when it is empty.
         */
        mP_INLINE
        explicit operator void * () const
        {
            return( _data_p );
        }

        /*
         * true when the address it holds is p; == nullptr is true when it is empty.
         */
        mP_INLINE
        bool operator == ( const void *p ) const
        {
            return( _data_p == p );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const void *p ) const
        {
            return( _data_p != p );
        }

        /*
         * compares the addresses of two carriers; a typed pointer is compared
         * through its get().
         */
        mP_INLINE
        bool operator == ( const shared_ptr& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        mP_INLINE
        bool operator != ( const shared_ptr& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * as == above, for a unique_ptr<void>: true when it holds the same
         * address. p is not touched.
         */
        /*
         * without these two, the unique_ptr<void> reaches
         * == ( const shared_ptr& ) through a temporary carrier that takes its
         * block over and destroys it
         */
        template<class A2>
        mP_INLINE
        bool operator == ( const unique_ptr<void, A2>& p ) const
        {
            return( _data_p == p.get() );
        }

        /*
         * the opposite of == p.
         */
        template<class A2>
        mP_INLINE
        bool operator != ( const unique_ptr<void, A2>& p ) const
        {
            return( _data_p != p.get() );
        }

        /*
         * the address of the block; nullptr when it is empty.
         */
        mP_INLINE
        void *get() const
        {
            return( _data_p );
        }

        /*
         * how many elements the block holds.
         */
        mP_INLINE
        size_t elements() const
        {
            return( _elements );
        }

        /*
         * how many bytes the block holds: elements() times the size of one element.
         */
        mP_INLINE
        size_t length() const
        {
            return( _elements * (size_t) abs( _length ) );
        }

        /*
         * exchanges the blocks of first and second, with their counters and all
         * they record; the counts of owners stay as they are.
         */
        friend void swap( shared_ptr& first, shared_ptr& second )
        {

            LockScheduler()
            {
                first.swapCounter( second );

                void   *swap_p = first._data_p;
                first. _data_p = second._data_p;
                second._data_p = swap_p;

                size_t  swap     = first._elements;
                first. _elements = second._elements;
                second._elements = swap;

                        swap   = first._length;
                first. _length = second._length;
                second._length = swap;

                deallocator_t d = first. _d;
                first. _d       = second._d;
                second._d       = d;

                dtor_t  dtor = first. _dtor;
                first. _dtor = second._dtor;
                second._dtor = dtor;
            }
            UnlockScheduler();
        }

    protected:
        void   *_data_p;
        size_t  _elements;
        int32_t _length;
        dtor_t  _dtor;

    protected:
        template<bool RESET = true>
        void release()
        {

            if( base::release() )
            {
                uint8_t *obj_p = (uint8_t *) _data_p;
                int32_t  total = (int32_t) _elements * _length;     // will be negative for non-class types

                for( int32_t i = 0; i < total; i += _length )       // if total is negative, this loop won't run
                {
                    _dtor( &obj_p[i] );
                }

                this->_d( _data_p );
            }

            if constexpr ( RESET )
            {
                _data_p   = nullptr;
                _elements = 0;
                _length   = 0;
                _dtor     = nullptr;
                this->_d  = this->_myD;
            }

        }

        mP_INLINE
        void claim( const shared_ptr& other )
        {
            _dtor     = other._dtor;
            _data_p   = other._data_p;
            _elements = other._elements;
            _length   = other._length;
            this->_d  = other._d;

            base::claim( other );
        }

        template<class T2, class A2>
        void claim( const shared_ptr<T2, A2>& other )
        {
            _dtor     = [] (const void * p ) { static_cast<const T2*>( p )->~T2(); };
            _data_p   = other._data_p;
            _elements = other._elements;
            _length   = (int32_t) sizeof( T2 ); if constexpr( std::is_trivially_destructible<T2>::value ) { _length = -_length; }
            this->_d  = other._d;

            base::claim( other );
        }

        template<class T2, class A2>
        void claim( const shared_ptr<T2[], A2>& other )
        {
            _dtor     = [] (const void * p ) { static_cast<const T2*>( p )->~T2(); };
            _data_p   = other._data_p;
            _elements = other._elements;
            _length   = (int32_t) sizeof( T2 ); if constexpr( std::is_trivially_destructible<T2>::value ) { _length = -_length; }
            this->_d  = other._d;

            base::claim( other );
        }

        template<class T2, class A2>
        friend class shared_ptr;
};

template<class T>
shared_ptr<T, void>::shared_ptr( const shared_ptr<void>& other )
{
    LockScheduler()
    {
        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        base::claim( other );
    }
    UnlockScheduler();
}

template<class T>
const shared_ptr<T, void>& shared_ptr<T, void>::operator = ( const shared_ptr<void>& other )
{
    LockScheduler()
    {
        release();

        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        base::claim( other );
    }
    UnlockScheduler();

    return( *this );
}

template<class T>
shared_ptr<T[], void>::shared_ptr( const shared_ptr<void>& other )
{
    LockScheduler()
    {
        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        base::claim( other );
    }
    UnlockScheduler();
}

template<class T>
const shared_ptr<T[], void>& shared_ptr<T[], void>::operator = ( const shared_ptr<void>& other )
{
    LockScheduler()
    {
        release();

        _data_p   = (T *) other._data_p;
        _elements = other._elements;
        this->_d  = other._d;

        base::claim( other );
    }
    UnlockScheduler();

    return( *this );
}

/*
 * shared_ptr<T, A> - a shared_ptr that takes its memory from the policy A
 *
 * it is a shared_ptr<T> and brings only its constructors and assignments. it
 * keeps its policy, also when it shares a block of another one: that block goes
 * back where it came from, and the next one comes from A.
 */
template<class T, class A>
class shared_ptr final: public shared_ptr<T, void>
{
    public:
        /*
         * creates an empty pointer.
         */
        shared_ptr()
        {
            this->setPolicy( &A::allocate, &A::deallocate );
        }

        /*
         * a new object from A, a copy of source.
         */
        shared_ptr( const T& source )
            : shared_ptr()
        {
            shared_ptr<T, void>::operator () ( source );
        }

        /*
         * as operator () ( args... ): a new object from A, constructed from args, a
         * copy of *p for a T *p, or the object of a pointer to a class derived from
         * T. a pointer to T, of any policy, and a carrier go to the constructors
         * below.
         */
        template<class... Args,
                 typename std::enable_if<
                     !( sizeof...(Args) == 1 &&
                        ( shared_ptr<T, void>::template is_same_carrier<typename std::decay<Args>::type>::value && ... ) )
                 >::type* = nullptr>
        shared_ptr( Args&&... args )
            : shared_ptr()
        {
            shared_ptr<T, void>::operator () ( std::forward<Args>( args )... );
        }

        /*
         * shares the object of other, which keeps its share: the move constructor
         * as well, as with shared_ptr<T>.
         */
        shared_ptr( const shared_ptr& other )
            : shared_ptr()
        {
            shared_ptr<T, void>::operator = ( other );
        }

        shared_ptr( shared_ptr&& other )
            : shared_ptr( static_cast<const shared_ptr&>( other ) )
        {
        }

        /*
         * as above, from a pointer of another policy.
         */
        template<class X, typename std::enable_if<std::is_base_of<shared_ptr<T, void>, X>::value, void>::type* = nullptr>
        shared_ptr( const X& other )
            : shared_ptr()
        {
            shared_ptr<T, void>::operator = ( other );
        }

        /*
         * shares the block of a carrier, as shared_ptr<T> does.
         */
        shared_ptr( const shared_ptr<void>& other )
            : shared_ptr()
        {
            shared_ptr<T, void>::operator = ( other );
        }

        /*
         * takes the object of a unique_ptr of any policy over; other is empty
         * afterwards.
         */
        template<class A2>
        shared_ptr( unique_ptr<T, A2>& other )
            : shared_ptr()
        {
            shared_ptr<T, void>::operator = ( other );
        }

        template<class A2>
        shared_ptr( const unique_ptr<T, A2>& other )
            : shared_ptr( const_cast<unique_ptr<T, A2>&>( other ) )
        {
        }

        template<class A2>
        shared_ptr( unique_ptr<T, A2>&& other )
            : shared_ptr( static_cast<unique_ptr<T, A2>&>( other ) )
        {
        }

        /*
         * shares the object of other and lets go of its own.
         */
        const shared_ptr& operator = ( const shared_ptr& other )
        {
            shared_ptr<T, void>::operator = ( other );
            return( *this );
        }

        const shared_ptr& operator = ( shared_ptr&& other )
        {
            shared_ptr<T, void>::operator = ( other );
            return( *this );
        }

        /*
         * as above, from a shared_ptr of any policy, to T or to a class derived from
         * T, and from a carrier. a template that takes only these: a value goes to
         * the constructors above and gets its memory from A.
         */
        template<class X, typename std::enable_if<smart::is_shared<X>::value, void>::type* = nullptr>
        const shared_ptr& operator = ( const X& other )
        {
            shared_ptr<T, void>::operator = ( other );
            return( *this );
        }

        /*
         * lets go of its object and takes that of a unique_ptr of any policy over;
         * other is empty afterwards.
         */
        template<class A2>
        const shared_ptr& operator = ( unique_ptr<T, A2>& other )
        {
            shared_ptr<T, void>::operator = ( other );
            return( *this );
        }

        /*
         * exchanges what the two hold, each with its deallocator; both keep their
         * policy.
         */
        friend void swap( shared_ptr& first, shared_ptr& second )
        {
            swap( static_cast<shared_ptr<T, void>&>( first ), static_cast<shared_ptr<T, void>&>( second ) );
        }

};

/*
 * shared_ptr<T[], A> - the array form of the above: a shared_ptr<T[]> that takes
 * its memory from the policy A
 */
template<class T, class A>
class shared_ptr<T[], A> final: public shared_ptr<T[], void>
{
    public:
        /*
         * creates an empty pointer.
         */
        shared_ptr()
        {
            this->setPolicy( &A::allocate, &A::deallocate );
        }

        /*
         * an array of n elements from A, as operator () ( n ).
         */
        explicit shared_ptr( size_t n )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator () ( n );
        }

        /*
         * a copy of the n elements of source, or of the elements of a vector.
         */
        shared_ptr( const T source[], size_t n )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator () ( source, n );
        }

        shared_ptr( const std::vector<T>& source )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator () ( source.data(), source.size() );
        }

        /*
         * T = char only: a copy of a string with its terminator.
         */
        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        shared_ptr( const char c[] )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator () ( c, std::strlen( c ) + 1 );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        shared_ptr( const std::string& s )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator () ( s.c_str(), s.length() + 1 );
        }

        /*
         * shares the array of other, which keeps its share: the move constructor
         * as well, as with shared_ptr<T[]>.
         */
        shared_ptr( const shared_ptr& other )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator = ( other );
        }

        shared_ptr( shared_ptr&& other )
            : shared_ptr( static_cast<const shared_ptr&>( other ) )
        {
        }

        /*
         * as above, from a pointer of another policy.
         */
        template<class X, typename std::enable_if<std::is_base_of<shared_ptr<T[], void>, X>::value, void>::type* = nullptr>
        shared_ptr( const X& other )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator = ( other );
        }

        /*
         * shares the block of a carrier, as shared_ptr<T[]> does.
         */
        shared_ptr( const shared_ptr<void>& other )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator = ( other );
        }

        /*
         * takes the array of a unique_ptr of any policy over; other is empty
         * afterwards.
         */
        template<class A2>
        shared_ptr( unique_ptr<T[], A2>& other )
            : shared_ptr()
        {
            shared_ptr<T[], void>::operator = ( other );
        }

        template<class A2>
        shared_ptr( const unique_ptr<T[], A2>& other )
            : shared_ptr( const_cast<unique_ptr<T[], A2>&>( other ) )
        {
        }

        template<class A2>
        shared_ptr( unique_ptr<T[], A2>&& other )
            : shared_ptr( static_cast<unique_ptr<T[], A2>&>( other ) )
        {
        }

        /*
         * shares the array of other and lets go of its own.
         */
        const shared_ptr& operator = ( const shared_ptr& other )
        {
            shared_ptr<T[], void>::operator = ( other );
            return( *this );
        }

        const shared_ptr& operator = ( shared_ptr&& other )
        {
            shared_ptr<T[], void>::operator = ( other );
            return( *this );
        }

        /*
         * as above, from a shared_ptr of any policy and from a carrier. a template that takes only these: a value goes to
         * the constructors above and gets its memory from A.
         */
        template<class X, typename std::enable_if<smart::is_shared<X>::value, void>::type* = nullptr>
        const shared_ptr& operator = ( const X& other )
        {
            shared_ptr<T[], void>::operator = ( other );
            return( *this );
        }

        /*
         * lets go of its array and takes that of a unique_ptr of any policy over;
         * other is empty afterwards.
         */
        template<class A2>
        const shared_ptr& operator = ( unique_ptr<T[], A2>& other )
        {
            shared_ptr<T[], void>::operator = ( other );
            return( *this );
        }

        /*
         * a copy of the elements of a vector or, for T = char, of a string with its
         * terminator, in a new array from A.
         */
        const shared_ptr& operator = ( const std::vector<T>& v )
        {
            shared_ptr<T[], void>::operator = ( v );
            return( *this );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const shared_ptr& operator = ( const char c[] )
        {
            shared_ptr<T[], void>::operator = ( c );
            return( *this );
        }

        template<class Q = T, typename std::enable_if<std::is_same<Q, char>::value, Q>::type* = nullptr>
        const shared_ptr& operator = ( const std::string& s )
        {
            shared_ptr<T[], void>::operator = ( s );
            return( *this );
        }

        /*
         * exchanges what the two hold, each with its deallocator; both keep their
         * policy.
         */
        friend void swap( shared_ptr& first, shared_ptr& second )
        {
            swap( static_cast<shared_ptr<T[], void>&>( first ), static_cast<shared_ptr<T[], void>&>( second ) );
        }

};

/*
 * shared_ptr p( x ) and shared_ptr p( &x ) without <...>: a pointer to the type of
 * x, of the default policy
 */
template<class T> shared_ptr( const T& )  -> shared_ptr<T>;
template<class T> shared_ptr( T * )       -> shared_ptr<T>;
template<class T> shared_ptr( const T * ) -> shared_ptr<T>;

/*
 * a new shared_ptr<T, A> that shares the object of p: the count goes up, p keeps
 * its share. unchecked: the address is taken over as it is, and nothing tells
 * whether p holds a T. the block keeps the deallocator it came with; A is the
 * policy the new pointer allocates from later.
 */
template<class T, class A = void, class T2, class A2>
shared_ptr<T, A> shared_cast( const shared_ptr<T2, A2>& p )
{
    return( shared_ptr<T, A>( shared_ptr<void>( p ) ) );
}

/*
 * as above, for an array: shared_cast<T>( p ) gives a shared_ptr<T[], A>.
 * elements() is taken over as it is: with sizeof( T ) other than sizeof( T2 )
 * it no longer counts the T.
 */
template<class T, class A = void, class T2, class A2>
shared_ptr<T[], A> shared_cast( const shared_ptr<T2[], A2>& p )
{
    return( shared_ptr<T[], A>( shared_ptr<void>( p ) ) );
}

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

