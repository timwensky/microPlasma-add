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
 * EXAMPLE 05: mA::stream and mA::channel - FIFOs that grow
 *******************************************************************************
 *
 * what it is:
 *   mA::stream<T> is a FIFO in chunks without an upper limit: a write that
 *   does not fit takes another chunk from the heap, a read gives drained
 *   chunks back. it never blocks - an empty stream reads nothing, at once.
 *   mA::channel<T> is the same buffer as a pipe between two tasks, with
 *   three things more: a session (Open() / Close(), so a reader can tell
 *   "nothing yet" from "nothing ever again"), a read that waits with a
 *   timeout, and separators that frame messages in a stream of items
 *
 * when to use it:
 *   a stream where a producer must never wait and memory may grow: a log, a
 *   record being built up. a channel where items go from one task to another
 *   and the receiver wants whole messages: a protocol, a command line. a
 *   fixed number of items of a fixed size between tasks is the job of
 *   mP::queue - a queue makes a fast producer wait, a stream takes memory
 *
 * what it shows:
 *   - a stream takes what its heap can give and says so: Write() returns how
 *     many items it took, Failed() stays set until Purge()
 *   - WriteMessage() puts a message and its separator in at once; a reader
 *     waiting in ReadMessage() gets it whole
 *   - Close() ends the session: the waiting reader returns at once, and
 *     IsClosed() tells this apart from a timeout
 *   - the writer is written against mA::IChannel<T>, "some channel": it does
 *     not know the chunk size, the allocator or the locking
 *
 * what to watch:
 *   - a channel reads without waiting until ReadTimeout() is set: its default
 *     is mT::timeout::NONE. a ReadMessage() with a timeout argument waits on
 *     its own
 *   - Close() ends every wait and throws away what is still in the channel
 *   - do not mix Read() and ReadMessage() on one channel: a plain read stops
 *     at a separator
 *   - mA::channel<int> c( 64 ) takes chunks of 64 items, c( false ) starts
 *     closed
 *   - an IChannel<T>& or IStream<T>& promises no locking; the concrete type
 *     does: mA:: locks every call, mA::sta:: none
 *
 * manual: user manual, Part VI, §6.7
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_channel.hpp"
#include "mA_stream.hpp"
#include <cstring>
#include <vector>

using namespace microPlasma;

/*
 * an allocator policy that gives out two blocks and then nothing more - a
 * heap that runs full, after two calls
 */
struct twoBlocks
{
    static inline uint32_t left = 2;

    static void *allocate( size_t size )
    {

        if( left == 0 )
        {
            return( nullptr );
        }

        --left;
        return( ::operator new( size ) );
    }

    static void deallocate( void *p )
    {
        ::operator delete( p );
    }

};

mA::stream<uint32_t, twoBlocks, 8> samples;         // chunks of eight items, at most two of them
mA::channel<char>                  line;            // open from the start

/*
 * a writer that knows only "some channel of char"
 */
void say( mA::IChannel<char>& out, const char *text )
{
    out.WriteMessage( text, std::strlen( text ) );
}

mP::task reader( []( mP::task *, void * )
{
    /*
     * a stream, in this task alone: it runs out of memory
     */
    uint32_t values[40];

    for( uint32_t i = 0; i < 40; ++i )
    {
        values[i] = i;
    }

    uint32_t written = samples.Write( values, 40 );

    expect( ( written > 0 ) && ( written < 40 ), "Write() took what the two chunks hold and returned at once - it never waits" );
    expect( samples.Failed(),                    "Failed(): the stream knows that a write fell short" );
    expect( samples.Count() == written,          "Count(): every item it took is in it" );

    uint32_t read = samples.Read( values, 40 );

    expect( ( read == written ) && ( values[0] == 0 ) && ( values[read - 1] == read - 1 ), "Read(): all of them back, in order" );

    samples.Purge();
    expect( !samples.Failed(), "Purge() empties the stream and clears Failed()" );

    /*
     * a channel between two tasks: whole messages
     */
    std::vector<char> message;

    expect( line.ReadMessage( message, 50 ) && ( message.size() == 5 ), "ReadMessage() waited for the first message and got it whole" );
    expect( std::memcmp( message.data(), "hello", 5 ) == 0,             "it is \"hello\"" );
    expect( line.ReadMessage( message, 50 ) && ( message.size() == 5 ), "the second one, a frame of its own" );
    expect( std::memcmp( message.data(), "world", 5 ) == 0,             "it is \"world\"" );

    uint32_t start = mP::kernel::Ticks();

    expect( !line.ReadMessage( message, 50 ), "no third message" );
    expect( line.IsClosed() && ( ( mP::kernel::Ticks() - start ) < 50 ),
            "IsClosed(): the writer closed the channel, the wait ended before its timeout" );

    finish();
}, 10, example::STACK );

mP::task writer( []( mP::task *, void * )
{
    say( line, "hello" );
    say( line, "world" );

    mP::task::Delay( 5 );                           // the reader takes both
    line.Close();                                   // the end of the session: every wait ends
}, 20, example::STACK );

int main()
{
    mP::kernel::Run();
}
