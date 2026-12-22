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
 * microplasma smart object base
 *
 ******************************************************************************/
#ifndef __mA_smartbase_HPP__
#define __mA_smartbase_HPP__

/**
 * include files
 *******************************************************************************
 */
#include "microPlasma.hpp"

/**
 * namespace
 *******************************************************************************
 */
namespace microPlasma
{
namespace mA
{
namespace smart
{
/**
 * global types
 *******************************************************************************
 */
/*
 * base — reference count holder for smart objects
 *******************************************************************
 *
 * PURPOSE:
 * Lightweight building block for reference-counted smart pointers
 * and similar shared-ownership types. Stores a heap-allocated
 * counter that can be claimed, incremented and decremented by
 * co-owners. The last releaser frees the counter.
 *
 * CONTRACT:
 *
 *   NOT thread-safe.
 *       All counter operations (acquire/claim/release/count) are
 *       plain, non-atomic memory accesses. It is the responsibility
 *       of the derived class to serialize access if it is used from
 *       multiple threads. This is a deliberate design choice so the
 *       class can also be used inside single-threaded contexts
 *       without paying the cost of atomics.
 *
 *   NOT lifecycle-managing.
 *       The destructor does not call release(). The derived class
 *       MUST call release() in its own destructor, otherwise the
 *       counter leaks.
 *
 *   NOT copyable or movable.
 *       Copy/move operations are deleted. Ownership transfer goes
 *       through claim() / swapCounter(), so that the derived class can
 *       decide on the right semantics.
 *
 *   NOT allocator-aware.
 *       The counter is allocated via global ::operator new. This
 *       keeps base free of allocator template parameters and lets
 *       the reference-counting overhead live on the system heap,
 *       independently of any framework allocator pool. It also
 *       means the counter stays reachable even if a framework pool
 *       is exhausted.
 *
 *   NOT OOM-tolerant.
 *       acquire() will dereference a null pointer if the system
 *       heap is exhausted. This is intentional on the target
 *       platform: an out-of-memory condition is treated as a hard
 *       failure that should trigger the hardware watchdog for a
 *       clean reset, not a silent degraded state.
 *
 * USAGE:
 *   class MyShared : public mA::smart::base {
 *       ~MyShared()                 { release(); }  // plus derived cleanup
 *       MyShared()                  { acquire(); }
 *       MyShared(const MyShared& o) { claim(o); }
 *       // ...
 *   };
 */
class base
{
    protected:
        /*
         * holds no counter: count() is 0 until acquire() or claim().
         */
        base()
            : _reference_p( nullptr )
        {
        }

        base( const base& other )       = delete;
        base( base&& other )            = delete;
        base& operator = ( base other ) = delete;

        /*
         * does not release the counter: the derived class calls release() in its
         * own destructor.
         */
        ~base()
        {
            // release(); // must be done by derived class
        }

        /*
         * exchanges the counters with other, for the swap() of a derived class; the
         * counts stay as they are. no swap() of its own: that would match any two
         * classes with this base and exchange the counters without the objects they
         * count.
         */
        void swapCounter( base& other )
        {
            size_t *swap_p     = _reference_p;
            _reference_p       = other._reference_p;
            other._reference_p = swap_p;
        }

    protected:
        /*
         * takes a new counter, set to 1, from the global operator new - for an
         * object the derived class has just made. a counter held before is not
         * released: release() comes first. when operator new fails it writes
         * through nullptr, see NOT OOM-tolerant above.
         */
        void acquire()
        {
             _reference_p = (size_t *) ::operator new( sizeof( size_t ) );
            *_reference_p = 1;
        }

        /*
         * shares the counter of other and counts one owner more; when other holds
         * none, it holds none either. a counter held before is not released:
         * release() comes first.
         */
        void claim( const base& other )
        {

            if( _reference_p = other._reference_p; _reference_p != nullptr )
            {
                ++( *_reference_p );
            }

        }

        /*
         * lets go of the counter: one owner less, and it holds none afterwards.
         *   true   it was the last owner: the counter is freed, and the derived
         *          class destroys the object
         *   false  others still share it, or it held no counter
         */
        bool release()
        {
            bool dispose = false;

            if( _reference_p != nullptr )
            {

                if( dispose = ( --( *_reference_p ) == 0 ); dispose )
                {
                    ::operator delete( _reference_p );
                }

                _reference_p = nullptr;
            }

            return( dispose );
        }

        /*
         * how many owners share the counter; 0 when it holds none.
         */
        size_t count() const
        {

            if( _reference_p == nullptr )
            {
                return( 0 );
            }

            return( *_reference_p );
        }

    private:
        size_t *_reference_p;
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

/**
 * class inline functions
 *******************************************************************************
 */

/**
 * namespace end
 *******************************************************************************
 */
}   // namespace smart
};  // namespace mA
};  // namespace microPlasma

#endif

