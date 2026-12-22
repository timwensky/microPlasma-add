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

        /*
         * binds the pointers to the functions given: _a to a, _d and _myD to d. a
         * class X<T, A> of the library derives from X<T>, the one of the default
         * policy, and binds it to the functions of A this way, before it takes any
         * memory.
         */
        void setPolicy( allocator_t a, deallocator_t d )
        {
            _a   = a;
            _d   =
            _myD = d;
        }

        /*
         * exchanges all three pointers with other, for the swap() of a container. no
         * swap() of its own: that would match any two classes with this base and
         * exchange their policies without the memory that belongs to them.
         */
        void swapPolicy( allocator& other )
        {
            allocator_t   swapA = _a;
            deallocator_t swapD = _d;
            deallocator_t swapM = _myD;

            _a   = other._a;
            _d   = other._d;
            _myD = other._myD;

            other._a   = swapA;
            other._d   = swapD;
            other._myD = swapM;
        }

    protected:
        mutable allocator_t   _a;
        mutable deallocator_t _d;
        mutable deallocator_t _myD;
};

};      // namespace mA

};      // namespace microPlasma

#endif  // __mA_allocator_HPP__
