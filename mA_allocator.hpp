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
 * microplasma add-on allocator
 *
 ******************************************************************************/
#ifndef __mA_allocator_HPP__
#define __mA_allocator_HPP__

/**
 * include files
 *******************************************************************************
 */
#include <type_traits>
#include "microPlasma.hpp"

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
/*
 * pointers to the two functions of an allocator policy: allocate( size ) returns
 * a block of size bytes or nullptr, deallocate( p ) gives a block back.
 */
using allocator_t   = void * (*) ( size_t );
using deallocator_t = void   (*) ( void * );

namespace standard
{
    /*
     * the default policy by its name: A = void, the global operator new and delete.
     */
    using allocator = void;
};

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
 * allocator - the allocator policy A of a class, held as three function pointers
 *
 * A supplies allocate and deallocate as static members with the signatures
 * void *( size_t ) and void ( void * ); A = void selects the global operator new
 * and delete, which the kernel routes to its heap. allocate must return nullptr
 * when it fails and must not throw. the class is a base of the containers, the
 * streams and the smart pointers of the library: its constructor is protected.
 *
 * _a allocates from A and _myD gives back to A. _d gives back the block the
 * derived class holds now: a smart pointer that takes a block over from one of
 * another policy takes its _d along, so the block is freed where it came from.
 */
template<class A>
class allocator
{
    public:
        /*
         * exchanges all three pointers of first and second.
         */
        friend void swap( allocator& first, allocator& second )
        {
            allocator_t   swapA = first._a;
            deallocator_t swapD = first._d;
            deallocator_t swapM = first._myD;

            first._a   = second._a;
            first._d   = second._d;
            first._myD = second._myD;

            second._a   = swapA;
            second._d   = swapD;
            second._myD = swapM;
        }

        /*
         * reference cast where only the allocator is different: the same object,
         * seen as an allocator<A2>& - nothing is copied, and the pointers stay
         * those of A.
         *
         * Safety: all allocator<A> specializations hold exactly three
         * function pointers in the same order, independent of A. They
         * therefore share identical object layout, and the reinterpret
         * cast between them is well-defined. The static_asserts below
         * verify this invariant at every instantiation so it cannot
         * silently break if the class is extended in the future.
         */
        template<class A2>
        operator allocator<A2>& ()
        {
            static_assert( sizeof ( allocator<A> ) == sizeof ( allocator<A2> ),
                           "allocator<A> and allocator<A2> must have identical size" );
            static_assert( alignof( allocator<A> ) == alignof( allocator<A2> ),
                           "allocator<A> and allocator<A2> must have identical alignment" );
            static_assert( std::is_standard_layout<allocator<A>> ::value,
                           "allocator<A> must be standard-layout for reinterpret_cast" );
            static_assert( std::is_standard_layout<allocator<A2>>::value,
                           "allocator<A2> must be standard-layout for reinterpret_cast" );

            return( reinterpret_cast<allocator<A2>&>( *this ) );
        }

    protected:
        /*
         * binds the pointers to A: _a to A::allocate, _d and _myD to A::deallocate;
         * with A = void to the global operator new and delete.
         */
        allocator()
        {

            if constexpr ( std::is_void<A>::value )
            {
                _a   = &::operator new;
                _d   =
                _myD = &::operator delete;
            }
            else
            {
                _a   = &A::allocate;
                _d   =
                _myD = &A::deallocate;
            }

        }

    protected:
        mutable allocator_t   _a;
        mutable deallocator_t _d;
        mutable deallocator_t _myD;
};

};      // namespace mA

};      // namespace microPlasma

#endif  // __mA_allocator_HPP__
