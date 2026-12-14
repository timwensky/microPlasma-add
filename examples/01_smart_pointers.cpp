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
 * EXAMPLE 01: mA::unique_ptr and mA::shared_ptr - smart pointers that travel
 *******************************************************************************
 *
 * what it is:
 *   smart pointers that allocate through an allocator policy A (A = void: the
 *   heap of the kernel) and remember who frees the block. unique_ptr has one
 *   owner, shared_ptr counts them. the array forms <T[]> carry their element
 *   count, so a whole buffer is one argument. the <void> carriers hold any of
 *   them without knowing the type
 *
 * when to use it:
 *   whenever an object or a buffer is handed from one part of the program to
 *   another - into a queue, a channel, a serialiser - and has to be freed
 *   exactly once, by whoever holds it last. shared_ptr where several parts
 *   keep it at the same time
 *
 * what it shows:
 *   - copying a unique_ptr transfers the object; copy() is the call that
 *     copies. equals() compares the objects, == the pointers
 *   - copying a shared_ptr shares: count() owners, one object
 *   - the array form: elements() counts the T, length() the bytes; a char
 *     array knows its strlen()
 *   - a unique_ptr<triangle_t> becomes a unique_ptr<shape_t>; the virtual
 *     destructor of the base makes it end as a triangle
 *   - messages of different types through one mP::queue: each one in a
 *     unique_ptr<void>, unpacked by a receiver that knows from the kind what
 *     is inside
 *
 * what to watch:
 *   - a copy transfers through a const reference, a parameter by value and a
 *     lambda that captures by value as well
 *   - unique_ptr<T> p; is empty, and p() allocates - for a plain struct
 *     without initialising it, like the elements of an array unless
 *     p( n, true ) asks for it
 *   - a base you convert to needs a virtual destructor, and it must be the
 *     first base of the class
 *   - a carrier records nothing: an array taken out as a scalar compiles and
 *     runs one destructor instead of n
 *   - unique_ptr<point_t> p( new point_t( 1, 2 ) ) copies the point and loses
 *     the one from new
 *   - every operation runs under the lock of the scheduler: constructors and
 *     destructors of T must not wait, and nothing here is for an interrupt
 *
 * manual: user manual, Part VI, §6.2 and §6.5
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_ptr.hpp"
#include <string>
#include <vector>

using namespace microPlasma;

struct point_t
{
    int32_t x;
    int32_t y;

    point_t( int32_t ax, int32_t ay ): x( ax ), y( ay )
    {
    }

    bool operator == ( const point_t& other ) const
    {
        return( ( x == other.x ) && ( y == other.y ) );
    }

};

class shape_t
{
    public:
        virtual ~shape_t()
        {
        }

        virtual uint32_t Corners() const
        {
            return( 0 );
        }

};

class triangle_t: public shape_t
{
    public:
        ~triangle_t() override
        {
            ++destroyed;
        }

        uint32_t Corners() const override
        {
            return( 3 );
        }

        static inline uint32_t destroyed = 0;
};

/*
 * a message: what it is, and the data in a carrier that does not know
 */
enum kind_t: uint32_t
{
    TEXT = 1,
    NUMBERS
};

struct message_t
{
    kind_t               kind;
    mA::unique_ptr<void> data;
};

mP::queue<message_t> inbox( 4 );

mP::task demo( []( mP::task *, void * )
{
    /*
     * unique_ptr: one owner, copying transfers
     */
    mA::unique_ptr<point_t> a( 3, 4 );              // point_t( 3, 4 ), allocated and constructed
    mA::unique_ptr<point_t> b = a;                  // a copy: the point moves over to b

    expect( !a && b && ( b->x == 3 ), "a copy transfers: a is empty, b owns the point" );

    mA::unique_ptr<point_t> c;

    c.copy( b );                                    // the call that does copy
    expect( ( c != nullptr ) && ( b != nullptr ), "copy() made a second point, b keeps its own" );
    expect( c.equals( b ) && ( c != b ),          "equals() compares the points, == and != the pointers" );

    /*
     * shared_ptr: copying shares
     */
    mA::shared_ptr<point_t> s( 5, 6 );

    {
        mA::shared_ptr<point_t> t = s;

        expect( ( s.count() == 2 ) && ( t.get() == s.get() ), "a copy of a shared_ptr shares: two owners, one point" );
    }

    expect( s.unique() && ( s->y == 6 ), "the copy is gone: s is the only owner, the point lives" );

    /*
     * the array form carries its count
     */
    mA::unique_ptr<uint32_t[]> words;

    words( 8, true );                               // eight words, each initialised to 0
    expect( ( words.elements() == 8 ) && ( words.length() == 32 ) && ( words[7] == 0 ),
            "elements() counts the words, length() the bytes: 8 and 32" );

    mA::unique_ptr<char[]> name( "pump" );          // from a string: the terminator comes along

    expect( ( name.elements() == 5 ) && ( name.strlen() == 4 ) && ( name.ToString() == "pump" ),
            "a char array: 5 elements with the terminator, strlen() 4, ToString() \"pump\"" );

    /*
     * to a base, with a virtual destructor
     */
    mA::unique_ptr<triangle_t> triangle;

    triangle();                                     // allocates one and constructs it

    mA::unique_ptr<shape_t> shape( triangle );      // moves into a pointer to its base

    expect( !triangle && ( shape->Corners() == 3 ), "unique_ptr<shape_t> took the triangle over" );

    shape.reset();
    expect( triangle_t::destroyed == 1, "reset() destroyed it as a triangle: ~shape_t() is virtual" );

    /*
     * <void> carriers: different types through one queue
     */
    message_t m;

    expect( ( inbox.Receive( m, 100 ) == mT::result::OK ) && ( m.kind == TEXT ), "the first message: TEXT" );

    mA::unique_ptr<char[]> text( m.data );          // out of the carrier, as what it is

    expect( text.ToString() == "start", "the carrier gave back a char array: \"start\"" );

    expect( ( inbox.Receive( m, 100 ) == mT::result::OK ) && ( m.kind == NUMBERS ), "the second: NUMBERS, through the same queue" );

    mA::unique_ptr<uint32_t[]> numbers( m.data );

    expect( ( numbers.elements() == 3 ) && ( numbers[2] == 30 ), "the carrier gave back three words, the last one 30" );

    finish();
}, 10, example::STACK );

mP::task producer( []( mP::task *, void * )
{
    message_t m;

    mA::unique_ptr<char[]> text( "start" );

    m.kind = TEXT;
    m.data = text;                                  // an array goes into a carrier by assignment
    inbox.Send( m );                                // the queue takes the message over, the carrier with it

    mA::unique_ptr<uint32_t[]> numbers( std::vector<uint32_t>{ 10, 20, 30 } );

    m.kind = NUMBERS;
    m.data = numbers;
    inbox.Send( m );
}, 20, example::STACK );

int main()
{
    mP::kernel::Run();
}
