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
 * EXAMPLE 02: mA::heap - a second heap, over memory of your own
 *******************************************************************************
 *
 * what it is:
 *   a complete malloc / free / realloc / calloc over a region you supply,
 *   with a garbage collection of its own if you want one. a subsystem gets a
 *   bounded heap of its own: in external RAM, in a linker section of its own,
 *   or just walled off so that its fragmentation cannot reach the rest.
 *   objalloc() / objfree() are its typed pair: objfree() runs the destructors
 *   without being told the type
 *
 * when to use it:
 *   when one part of the application must not take memory from the others,
 *   or its memory lies somewhere else. an allocator policy on top of it - two
 *   static functions - lets every container and smart pointer of the library
 *   allocate there. mP::mempool is the other choice: a kernel object whose
 *   malloc() can wait; mA::heap returns nullptr instead
 *
 * what it shows:
 *   - available() is the largest free block, not all the free memory: a hole
 *     between two blocks does not add to it
 *   - objalloc( n, prototype ) makes n copies, objfree() destroys them
 *   - an allocator policy on this heap, and a unique_ptr that allocates
 *     through it
 *   - the deallocator travels with the block: a pointer of another policy
 *     takes the buffer over and frees it back into the heap it came from
 *
 * what to watch:
 *   - free() and objfree() are a pair with malloc() and objalloc(): never
 *     cross them, the block header is in a different place
 *   - for an integral type one value is the count: objalloc<int>( 5 ) are
 *     five zeros, objalloc<int>( 1, 5 ) one five
 *   - the third argument of the constructor caps the garbage collection of
 *     this heap in bytes; 0, as here, frees at once - so the numbers can be
 *     checked right after free(). the default collects later
 *   - blocks are aligned to 4 bytes; a type that needs 8 does not compile
 *     with objalloc()
 *   - a heap given too little memory, or none, stays unusable without a word
 *
 * manual: user manual, Part VI, §6.2 and §6.9
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_heap.hpp"
#include "mA_ptr.hpp"
#include <string>

using namespace microPlasma;

alignas( 8 ) uint8_t region[2048];                  // the memory of the second heap
mA::heap             external( region, sizeof( region ), 0 );  // 0: no garbage collection, free() frees at once

/*
 * an allocator policy: two static functions, here on the second heap
 */
struct fromExternal
{
    static void *allocate( size_t size )
    {
        return( external.malloc( size ) );
    }

    static void deallocate( void *p )
    {
        external.free( p );
    }

};

struct sensor_t
{
    std::string name;

    sensor_t(): name( "unnamed" )
    {
        ++alive;
    }

    sensor_t( const sensor_t& other ): name( other.name )
    {
        ++alive;
    }

    ~sensor_t()
    {
        --alive;
    }

    static inline int32_t alive = 0;
};

mP::task demo( []( mP::task *, void * )
{
    /*
     * available(): the largest free block
     */
    void *a = external.malloc( 400 );
    void *b = external.malloc( 400 );
    void *c = external.malloc( 400 );

    external.free( b );                             // a hole between a and c

    size_t unused = external.size() - external.allocated();

    expect( ( a != nullptr ) && ( c != nullptr ), "three blocks of 400 bytes from the 2048 of the region" );
    expect( external.available() < unused,        "available() is less than all that is free: the hole of b is not part of the largest block" );

    external.free( a );
    external.free( c );
    expect( external.allocated() == 0, "freed at once - this heap has no garbage collection" );

    /*
     * objalloc() and objfree(): the destructors run without the type
     */
    {
        sensor_t prototype;

        prototype.name = "temperature";

        sensor_t *sensors = external.objalloc<sensor_t>( 3, prototype );

        expect( ( sensors != nullptr ) && ( sensor_t::alive == 4 ) && ( sensors[2].name == "temperature" ),
                "objalloc( 3, prototype ): three sensors, copies of the prototype" );

        external.objfree( sensors );
        expect( sensor_t::alive == 1, "objfree() ran their three destructors" );
    }

    /*
     * a smart pointer that allocates from the second heap
     */
    {
        mA::unique_ptr<uint32_t[], fromExternal> buffer;

        buffer( 64 );                               // 64 words from the second heap
        expect( external.allocated() > 64 * sizeof( uint32_t ), "the buffer came from the second heap" );

        mA::unique_ptr<uint32_t[]> plain( buffer );  // a pointer of the default policy takes it over

        expect( !buffer && ( plain.elements() == 64 ), "a pointer of another policy took the buffer over" );
    }

    expect( external.allocated() == 0, "and freed it into the heap it came from: the deallocator travelled with the block" );

    finish();
}, 10, example::STACK );

int main()
{
    mP::kernel::Run();
}
