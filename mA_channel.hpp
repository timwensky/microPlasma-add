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
 * microPlasma add-on: mA::channel
 *
 ******************************************************************************/
#ifndef __mA_channel_HPP__
#define __mA_channel_HPP__

/**
 * include files
 *******************************************************************************
 */
#include <cstddef>
#include <memory>
#include <vector>
#include "microPlasma.hpp"
#include "mA_allocator.hpp"
#include "mA_ptr.hpp"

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
namespace CHANNEL
{
    const uint32_t ALL               = UINT32_MAX;
    const size_t   DEFAULT_CHUNKSIZE = 128;
};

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
 * IChannel - the interface of a channel
 *
 * a producer or a consumer written against IChannel<T> knows neither the chunk
 * size, nor the allocator, nor the locking of the channel behind it. it
 * promises no locking either: the concrete type does - mA::channel locks every
 * call, mA::sta::channel none. T is the type of the items. the defaults here
 * are those of a channel without a read timeout and without separators.
 */
template<typename T>
class IChannel
{
    public:
        /*
         * see IStream: deleting through the interface must reach the concrete
         * destructor
         */
        virtual ~IChannel() = default;

        /*
         * opens the channel; true when it was closed, false when it was open
         * already.
         */
        virtual bool     Open()     = 0;

        /*
         * closes the channel: every waiting read returns, what is buffered is
         * discarded, writes are refused. true when it was open, false when it was
         * closed already.
         */
        virtual bool     Close()    = 0;

        /*
         * true when the channel is open.
         */
        virtual bool     IsOpen()   = 0;

        /*
         * true when the channel is closed.
         */
        virtual bool     IsClosed() = 0;

        /*
         * appends a copy of item, without waiting. false when it is not in: the
         * channel is closed, or there is no memory.
         */
        virtual bool     WriteOne( const T& item )            = 0;

        /*
         * appends copies of the n items, items[0] first, without waiting. returns
         * how many it took: n; fewer for want of memory - the first ones; 0 when
         * the channel is closed.
         */
        virtual size_t   Write( const T items[], size_t n )   = 0;

        /*
         * takes the oldest item into item; waits up to ReadTimeout() while there
         * is none. false when none came, the channel is closed or the read stands
         * at a separator; item is changed only with true.
         */
        virtual bool     ReadOne( T& item )                   = 0;

        /*
         * takes up to n of the oldest items into items, oldest first, but not past
         * the next separator; waits up to ReadTimeout() while fewer are there.
         * returns how many it took.
         */
        virtual size_t   Read( T items[], size_t n )          = 0;

        /*
         * as Read(), but drops the items; returns how many.
         */
        virtual size_t   Skip( size_t n )                     = 0;

        /*
         * takes back up to n of the newest items, of those written after the
         * newest separator; returns how many.
         */
        virtual size_t   Strip( size_t n )                    = 0;

        /*
         * discards every item and every separator; the channel stays open.
         */
        virtual void     Purge()                              = 0;

        /*
         * how many items a read can see now; 0 here, for a channel without a
         * count.
         */
        virtual size_t   Count() { return( 0 ); }

        /*
         * takes the lock of the channel, to make several calls one step for the
         * other tasks; nothing here, for a channel without one.
         */
        virtual void     Lock()   { }

        /*
         * gives the lock back; nothing here.
         */
        virtual void     Unlock() { }

        /*
         * waits up to ReadTimeout() until the channel holds n items - n counts
         * items, it is not a timeout. true when they are there.
         */
        virtual bool     Wait( size_t n = 1 )                                 = 0;

        /*
         * waits up to timeout ticks until the channel is open; true when it is.
         */
        virtual bool     WaitOpen( uint32_t timeout = mT::timeout::INFINITE ) = 0;

        /*
         * the timeout, in ticks, of every read and wait that takes none of its
         * own. the base has no notion of a timeout: 0.
         */
        virtual uint32_t ReadTimeout()                       { return( 0 ); }

        /*
         * sets that timeout and returns it. the base ignores the new value and
         * returns 0.
         */
        virtual uint32_t ReadTimeout( uint32_t /*timeout*/ ) { return( 0 ); }

        /*
         * marks the current write position as a read boundary: reads stop there.
         * the base has no separators: setting and dropping them does nothing.
         */
        virtual void     SetSeparator()         { }

        /*
         * drops the oldest boundary; nothing here.
         */
        virtual void     ResetSeparator()       { }

        /*
         * drops every boundary; nothing here.
         */
        virtual void     ClearSeparators()      { }

        /*
         * true when a boundary is set; false here.
         */
        virtual bool     HasSeparator()   const { return( false ); }

        /*
         * how many boundaries are set; 0 here.
         */
        virtual size_t   SeparatorCount() const { return( 0 );     }

        /*
         * message framing: a write that closes a segment behind itself, and a
         * read that opens the next one. on a base without separators these
         * fall back to a plain Write/Read, which is the sensible no-op.
         *
         * an implementation that really keeps separators MUST override both:
         * WriteMessage() to place the separator under the same lock as the
         * write, and ReadMessage() to drop the boundary only once the message
         * behind it is spent. see mA::channel for why either alone is wrong.
         *
         * this default: Write( items, n ), then SetSeparator(); it returns what
         * Write() returned.
         */
        virtual size_t WriteMessage( const T items[], size_t n )
        {
            uint32_t result = Write( items, n );

            SetSeparator();

            return( result );
        }

        /*
         * reads a message, or the next part of it, into items - at most n items,
         * waiting up to ReadTimeout():
         *
         * result > 0: message complete, that many items read
         * result < 0: partial, -result items read
         * result = 0: timeout, or closed
         *
         * a base without separators never completes a message, so its result
         * is negative, or 0. this default: Read( items, n ), then
         * ResetSeparator().
         */
        virtual int32_t ReadMessage( T items[], size_t n )
        {
            int32_t result = (int32_t) Read( items, n );

            ResetSeparator();

            return( -result );
        }

        /*
         * as ReadMessage( items, n ), with a timeout of its own instead of the
         * channel's ReadTimeout().
         * the generic base can only save and restore that setting around the
         * call - meanwhile the other readers wait with it as well; an
         * implementation that can pass the timeout down to its wait should
         * override this - mA::channel does.
         */
        virtual int32_t ReadMessage( T items[], size_t n, uint32_t timeout )
        {
            uint32_t saved = ReadTimeout();

            ReadTimeout( timeout );

            int32_t result = ReadMessage( items, n );

            ReadTimeout( saved );

            return( result );
        }

    public:
        /*
         * as WriteOne( *item_p ), for a pointer to T or to a class derived from T.
         * a template: no U can be deduced from 0 or nullptr, so a number - 0 too -
         * goes to WriteOne( const T& ). hidden in mA::channel, which declares
         * WriteOne( const T& ) anew; it has a template of its own for a pointer
         * to T.
         */
        template<typename U, typename = std::enable_if_t<std::is_convertible<const U *, const T *>::value>>
        bool WriteOne( const U *item_p ) { return( WriteOne( *item_p ) ); }

        /*
         * as ReadOne( *item_p ).
         */
        bool ReadOne( T *item_p )        { return( ReadOne( *item_p ) ); }

};


/*
 * multi threaded channel
 *
 * a stream with session and synchronization semantics. extends the basic
 * stream feature set with:
 *   - Open/Close lifecycle; operations before Open() / after Close() return 0
 *   - blocking ReadOne/Read/Skip that wait up to ReadTimeout() for data
 *   - Wait(n) / WaitOpen() to await availability / open state
 *   - Separator list: SetSeparator() pushes a read boundary marker onto a
 *     FIFO. Subsequent reads only see items up to the oldest (head) marker,
 *     even while new writes keep coming in. ResetSeparator() removes the
 *     head marker, exposing the next segment. ClearSeparators() drops all
 *     markers, making everything visible again.
 *   - Message framing: WriteMessage() is Write() plus SetSeparator() under one
 *     lock, so a concurrent writer cannot land inside the message just framed;
 *     it takes a message whole or not at all.
 *     ReadMessage() is Read() that drops the boundary once the message behind
 *     it is spent -- a short read keeps the marker, so the remainder stays
 *     part of that message instead of merging into the next one. it returns
 *     int32_t: > 0 complete, < 0 that many items but not complete, 0 timeout
 *     or closed.
 *   - Strip(n): remove items from the write end (rolls back write chunk).
 *     if separators are active, only items written after the newest
 *     separator can be stripped.
 *
 * synchronization:
 *   - _itemCount is a mP::integral<uint32_t>: atomic counter + lock +
 *     condition variable + abort. it replaces a separate lock entirely.
 *   - all critical sections (internal and external) go through Lock() /
 *     Unlock(). sta::channel overrides them to no-ops so the same code
 *     runs unlocked for single-threaded use. _itemCount's lock is recursive,
 *     so nested Lock() calls within the same thread are safe.
 *   - Close() calls _itemCount.Abort() to release any pending waiters.
 *
 * T is the type of the items; A the allocator policy of the chunks - void,
 * the default, takes them through the global operator new/delete, which the
 * kernel routes to its heap; CHUNKSIZE the items per chunk, unless the
 * constructor gives another number. a channel of another policy,
 * channel<T, A, CHUNKSIZE>, is a channel<T, void, CHUNKSIZE> and brings only
 * its constructors: code written for the default policy takes a channel of
 * every policy.
 *
 * a default-constructed channel is OPEN; channel( false ) starts closed.
 * reads wait only once ReadTimeout() is set: its default is mT::timeout::NONE,
 * so until then nothing waits: a read takes what is there, Wait() only looks.
 * Close() ends every wait and discards what is buffered. a channel can be
 * moved, not copied.
 */
template<typename T, class A = void, size_t CHUNKSIZE = CHANNEL::DEFAULT_CHUNKSIZE>
class channel;

template<typename T, size_t CHUNKSIZE>
class channel<T, void, CHUNKSIZE>: public mA::IChannel<T>, public allocator<void>
{
    static_assert( CHUNKSIZE > 0,
                   "mA::channel CHUNKSIZE template parameter must be > 0" );

    public:
        /*
         * an open channel with chunks of CHUNKSIZE items; the first chunk is
         * taken at once, as Open(). reads do not wait until ReadTimeout() sets a
         * timeout.
         */
        channel()
            : channel( CHUNKSIZE, true )
        {
        }

        /*
         * as channel(), with chunks of chunkSize items; 0 takes CHUNKSIZE.
         * channel( open ) is a template that takes only a bool, so a number goes
         * here: channel( 64 ) takes chunks of 64 items, channel( false ) starts
         * closed.
         */
        explicit channel( size_t chunkSize )
            : channel( chunkSize, true )
        {
        }

        /*
         * as channel(), but open only when open is true: channel( false ) starts
         * closed, without a chunk, until Open().
         */
        template<typename B, typename std::enable_if<std::is_same<B, bool>::value, void>::type* = nullptr>
        explicit channel( B open )
            : channel( CHUNKSIZE, open )
        {
        }

        /*
         * a channel with chunks of chunkSize items - 0 takes CHUNKSIZE - opened
         * at once, as Open(), when open is true. the read timeout starts at
         * mT::timeout::NONE.
         */
        channel( size_t chunkSize, bool open )
            : channel( chunkSize, open, &::operator new, &::operator delete )
        {
        }

    protected:
        /*
         * as above, with the chunks taken from a and given back to d: the
         * constructors of channel<T, A, CHUNKSIZE> hand over the functions of A.
         */
        channel( size_t chunkSize, bool open, allocator_t a, deallocator_t d )
            : _writeChunk_p( nullptr ),
              _readChunk_p ( nullptr ),
              _writeIndex  ( 0 ),
              _readIndex   ( 0 ),
              _chunkSize   ( chunkSize ? chunkSize : CHUNKSIZE ),
              _readTimeout ( mT::timeout::NONE )
        {
            setPolicy( a, d );

            _itemCount = 0;

            if( open )
            {
                Open();
            }

        }

    public:
        /*
         * as Close(): waiting reads return, the items are destroyed and the
         * chunks given back. no task may use the channel any more.
         */
        virtual ~channel()
        {
            Close();
        }

        channel( const channel& other )              = delete;
        channel& operator = ( const channel& other ) = delete;

        /*
         * takes over the contents of other - items, separators, chunk size, read
         * timeout, allocator and open state; other is left closed and empty.
         * takes no lock: neither channel may be in use by another task meanwhile.
         *
         * delegate to the "closed" ctor to leave *this in a valid state
         * before swapping. move ctor must not allocate a chunk -- swap would
         * immediately discard it.
         */
        channel( channel&& other )
            : channel( CHUNKSIZE, false )
        {
            swap( *this, other );
        }

        /*
         * exchanges the contents of the two channels, as swap(): other takes the
         * old contents of this one, which go when it is closed or destroyed.
         * takes no lock.
         */
        channel& operator = ( channel&& other )
        {
            swap( *this, other );
            return( *this );
        }

    public:
        /*
         * takes the lock of the channel - the object lock of its item count,
         * which the channel takes around its own work as well: recursive, with
         * priority inheritance, without a timeout. it makes several calls one
         * step for the other tasks. a task that blocks while it holds the lock -
         * also in a read or Wait() of this channel - loses it to the next task
         * that wants it (see mP::lock).
         *
         * all internal critical sections inside channel also call Lock()/Unlock(),
         * so overriding them in sta::channel to no-ops disables locking entirely
         * for single-threaded use.
         */
        virtual void Lock()
        {
            _itemCount.Lock();
        }

        /*
         * gives one Lock() back; the lock is free again when every Lock() is
         * given back. a task that does not hold it changes nothing.
         */
        virtual void Unlock()
        {
            _itemCount.Unlock();
        }

    public:
        /*
         * opens the channel and takes its first chunk from the allocator - without
         * memory it opens without one, and the first write fetches it. resumes the
         * tasks waiting in WaitOpen(). true when it was closed; false when it was
         * open already, and nothing changes.
         */
        virtual bool Open()
        {
            bool wasClosed;

            Lock();
            {

                if( wasClosed = !_open; wasClosed )
                {
                    _open         = true;
                    _readChunk_p  =
                    _writeChunk_p = allocate();

                    /*
                     * without memory the channel opens without a chunk, the first write fetches it
                     */
                    if( _writeChunk_p != nullptr )
                    {
                        _chunkList.AddTail( _writeChunk_p );
                    }

                }

            }
            Unlock();

            return( wasClosed );
        }

        /*
         * closes the channel: every task waiting in a read or in Wait() returns at
         * once, every separator and every buffered item is discarded - the items
         * destroyed - and the chunks go back to the allocator. from then on writes
         * are refused and reads return nothing, until Open(). tasks waiting in
         * WaitOpen() keep waiting. true when it was open; false when it was closed
         * already.
         */
        virtual bool Close()
        {
            bool wasOpen;

            Lock();
            {

                if( wasOpen = _open; wasOpen )
                {
                    /*
                     * publish closed state and release any pending waiters.
                     */
                    Lock();
                    {
                        _open = false;
                        _itemCount.Abort();
                    }
                    Unlock();

                    /*
                     * clear separators and destruct any remaining items
                     */
                    _separators.clear();
                    skip( CHANNEL::ALL );

                    /*
                     * release all chunks
                     */
                    purgeList( _chunkList );

                    _writeChunk_p = nullptr;
                    _readChunk_p  = nullptr;
                    _writeIndex   = 0;
                    _readIndex    = 0;
                }

            }
            Unlock();

            return( wasOpen );
        }

        /*
         * true when the channel is open.
         */
        virtual bool IsOpen()
        {
            return( (bool) _open );
        }

        /*
         * true when the channel is closed.
         */
        virtual bool IsClosed()
        {
            return( !IsOpen() );
        }

        /*
         * waits until the channel holds at least n items - n counts items, it is
         * not a timeout - for up to ReadTimeout() ticks: with the default NONE it
         * only looks. items behind a separator count as well, so a read may see
         * fewer. takes nothing out. true when the n items are there; false when
         * they did not come in time, the channel is or gets closed, or the waiting
         * task was aborted.
         */
        bool Wait( size_t n = 1 )
        {
            bool success;

            Lock();
            {

                if( success = _open; success )
                {
                    success = ( _itemCount.WaitUntil( n, mT::integral::equal_greater, _readTimeout ) == mT::result::OK );
                }

            }
            Unlock();

            return( success );
        }

        /*
         * waits until the channel is open, for up to timeout ticks; returns at once
         * if it is. true when it is open; false on timeout, or when the waiting
         * task was aborted.
         */
        bool WaitOpen( uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _open.Wait( timeout ) == mT::result::OK );
        }

    public:
        /*
         * appends a copy of item. never waits: when the last chunk is full the
         * channel takes another from the allocator. false when the channel is
         * closed, or there is no memory for that chunk - nothing is added then.
         */
        virtual bool WriteOne( const T& item )
        {
            bool success;

            Lock();
            {

                if( success = _open; success )
                {
                    success = writeOne( item );
                }

            }
            Unlock();

            return( success );
        }

        /*
         * as WriteOne( *item_p ), for a pointer to T. the form of IChannel is
         * hidden here by WriteOne( const T& ); a template brings it back where a
         * using-declaration would not do: no U can be deduced from 0 or nullptr,
         * so WriteOne( 0 ) stays with WriteOne( const T& ), and a pointer to T is
         * not taken for a bool when T is bool.
         */
        template<typename U, typename = std::enable_if_t<std::is_same<U, T>::value>>
        bool WriteOne( const U *item_p )
        {
            return( WriteOne( *item_p ) );
        }

        /*
         * appends copies of the n items, items[0] first, in one step for the other
         * tasks. never waits. returns how many it took: n; fewer when the
         * allocator ran out of memory for a chunk - the first ones are in, the
         * rest is not; 0 when the channel is closed.
         */
        virtual size_t Write( const T items[], size_t n )
        {
            uint32_t result;

            Lock();
            {
                result = ( _open ) ? write( items, n ) : 0;
            }
            Unlock();

            return( result );
        }

        /*
         * Write() followed by SetSeparator(), but under ONE lock.
         *
         * that is the whole reason this exists as its own function rather than
         * two calls: between a Write() and a SetSeparator() another task can
         * write, and its items would land inside THIS message's segment. the
         * separator only means anything if it is placed on the write position
         * that this call left behind.
         *
         * a message is taken whole or not at all: without memory for all of it,
         * what was written is taken back. returns n; 0 when the channel is
         * closed or the memory ran out. never waits. the separator is set behind
         * all that is not framed yet, so items of a plain Write() before it
         * become part of this message; n 0 writes nothing and returns 0, but
         * frames such items all the same.
         */
        virtual size_t WriteMessage( const T items[], size_t n )
        {
            uint32_t result = 0;

            Lock();
            {

                if( _open )
                {

                    /*
                     * a message comes whole or not at all: a part of it behind a separator
                     * would pass for the whole message. without memory for all of it, what
                     * was written goes again, under the same lock
                     */
                    if( result = write( items, n ); result != n )
                    {
                        Strip( result );
                        result = 0;
                    }
                    else if( uint32_t post = (uint32_t) _itemCount - totalSeparated(); post != 0 )
                    {
                        _separators.push_back( post );
                    }

                }

            }
            Unlock();

            return( result );
        }

        /*
         * as WriteMessage( message.get(), message.elements() ).
         *
         * carrier forms: the length comes from the carrier itself. the items
         * are copied into the channel as always, so the carrier stays with the
         * caller and may be reused immediately.
         */
        template<class A2>
        size_t WriteMessage( const mA::unique_ptr<T[], A2>& message )
        {
            return( WriteMessage( message.get(), message.elements() ) );
        }

        /*
         * as above, for a shared_ptr.
         */
        template<class A2>
        size_t WriteMessage( const mA::shared_ptr<T[], A2>& message )
        {
            return( WriteMessage( message.get(), message.elements() ) );
        }

        /*
         * as WriteMessage( message.data(), message.size() ).
         */
        size_t WriteMessage( const std::vector<T>& message )
        {
            return( WriteMessage( message.data(), message.size() ) );
        }

        /*
         * takes the oldest item into item - moved out, if it can be. while the
         * channel is empty it waits, up to ReadTimeout() ticks from the call
         * however often it looks. false when nothing came in that time, the
         * channel is or gets closed, the read stands at a separator - until
         * ResetSeparator() - or the waiting task was aborted; item is changed
         * only with true.
         */
        bool ReadOne( T& item )
        {
            uint32_t begin   = mP::kernel::Ticks();
            uint32_t timeout = _readTimeout;

            /*
             * try once under lock. if empty-but-still-open, wait for data,
             * then retry. partial-completion loop rather than recursion.
             */
            while( true )
            {
                bool success;
                bool finished;

                Lock();
                {
                    finished = isReadFinished();

                    if( success = ( !finished ) && ( _itemCount > 0 ); success )
                    {
                        readOne( item );
                    }

                }
                Unlock();

                if( success )
                {
                    return( true );
                }

                if( finished )
                {
                    return( false );
                }

                /*
                 * wait for data, one deadline for the whole call: an item that
                 * another reader took first does not start the time anew (see
                 * waitForMore()) -- may be aborted by Close().
                 */
                if( !waitForMore( 1, begin, timeout ) )
                {
                    return( false );
                }

            }

        }

        /*
         * as ReadOne( *item_p ).
         */
        bool ReadOne( T *item_p )
        {
            return( ReadOne( *item_p ) );
        }

        /*
         * takes up to n of the oldest items into items, oldest first - moved out,
         * if they can be - but not past the next separator. when fewer than n are
         * there and no separator ends the read, it waits until the channel holds
         * as many items as are still missing, or a separator ends the read: it
         * looks for one with every item that comes and once more at the end, so
         * a shorter message ends the wait as well. the wait lasts up to
         * ReadTimeout() ticks from the call, however often it looks; ended
         * without the items, it leaves those that came meanwhile in the channel.
         * returns how many it took; 0 at a separator the read stands at, on a
         * closed channel, or when nothing came. n CHANNEL::ALL takes all that a
         * read can see, without waiting.
         */
        size_t Read( T items[], size_t n )
        {
            return( readLoop( items, n, _readTimeout ) );
        }

        /*
         * Read() that drops the message boundary behind it.
         *
         * Read() stops at the boundary by itself, so n may safely be larger
         * than the message - the separator ends the read, not n, also one that
         * comes while the call waits as Read() does: a shorter message from
         * WriteMessage() ends the call as soon as it is there.
         *
         * the boundary is dropped only once the message behind it is spent.
         * a plain ResetSeparator() would drop it whatever n was, and a short
         * read would then merge its own unread remainder into the following
         * message - framing lost, silently. here a short read leaves the
         * marker in place, so the remainder stays part of THIS message and the
         * next call continues it.
         *
         * unlike WriteMessage() this cannot hold one lock across both halves,
         * because Read() blocks. that is harmless: writers only ever push_back
         * onto the separator FIFO, the head is the reader's alone.
         *
         * the SIGN of the return value carries what a separate flag otherwise
         * would -- a short read of a long message and a full read of a short
         * one are told apart without an out parameter:
         *
         *   > 0   message fully delivered, that many items read
         *   < 0   partial: -result items read. buffer was too small, or the
         *         writer has not finished. call again to continue the SAME
         *         message
         *   = 0   nothing was read within the timeout - or the channel was
         *         closed, which IsClosed() tells apart
         *
         * a read loop therefore ends on 0, otherwise it spins forever against
         * a writer that stopped:
         *
         *   while( ( got = ch.ReadMessage( &buf[pos], sizeof( buf ) - pos ) ) != 0 )
         *   {
         *       if( got > 0 ) { handle( buf, pos + got ); pos = 0; }
         *       else          { pos -= got; }
         *   }
         *
         * two forms. the short one uses the channel's ReadTimeout(); the other
         * takes its own and passes it down to the wait rather than writing it
         * into _readTimeout, so one reader can give a single message a
         * different deadline without disturbing the others.
         *
         * with no separator set at all there is no message to complete, so the
         * result is negative and the call behaved exactly like Read().
         *
         * TWO LIMITS OF THIS ENCODING
         *
         * 1. a segment already drained to its boundary by a plain Read() keeps
         *    a zero length marker. ReadMessage() then completes it having read
         *    nothing and returns 0 - indistinguishable from a timeout. do not
         *    mix Read() and ReadMessage() on one channel.
         * 2. n beyond 2^31 items would overrun the sign. far past what a
         *    channel can hold, but it is the formal limit.
         */
        int32_t ReadMessage( T items[], size_t n, uint32_t timeout )
        {
            int32_t result = (int32_t) readLoop( items, n, timeout );
            bool    complete;

            Lock();
            {
                complete = ( !_separators.empty() ) && ( _separators.front() == 0 );

                if( complete )
                {
                    _separators.erase( _separators.begin() );
                }

            }
            Unlock();

            return( complete ? result : -result );
        }

        /*
         * as ReadMessage( items, n, ReadTimeout() ).
         */
        int32_t ReadMessage( T items[], size_t n )
        {
            return( ReadMessage( items, n, _readTimeout ) );
        }

        /*
         * takes the next whole message - one framed by a separator - into a new
         * array in message, sized to it, and drops the separator; waits up to
         * timeout ticks from the call for one, however often another reader takes
         * one first, with timeout NONE it only looks. the old content of message
         * is released in any case; without memory for the array the message
         * stays in the channel.
         *
         * carrier forms. the array is sized to the message, so a partial read
         * cannot happen and there is no sign to interpret.
         *
         * the carrier IS the answer: on success it holds exactly the message,
         * on failure it is reset() / resized to 0. the bool only spares the
         * caller a look at elements() - it carries nothing the carrier does
         * not already say. failure is a timeout, a closed channel, or no
         * memory for the array; the three are not told apart.
         *
         * unlike the buffer forms these WAIT for a complete frame before they
         * can size anything, so the writer must use WriteMessage() - a channel
         * fed by plain Write() never frames and these will time out.
         *
         * do not mix them with Read(): a separator that a plain Read() drained to
         * nothing stands in front, and they see no message until it is dropped.
         */
        template<class A2>
        bool ReadMessage( mA::unique_ptr<T[], A2>& message, uint32_t timeout )
        {
            return( readMessagePointer( message, timeout ) );
        }

        /*
         * as ReadMessage( message, ReadTimeout() ).
         */
        template<class A2>
        bool ReadMessage( mA::unique_ptr<T[], A2>& message )
        {
            return( readMessagePointer( message, _readTimeout ) );
        }

        /*
         * as the unique_ptr form above, for a shared_ptr.
         */
        template<class A2>
        bool ReadMessage( mA::shared_ptr<T[], A2>& message, uint32_t timeout )
        {
            return( readMessagePointer( message, timeout ) );
        }

        /*
         * as ReadMessage( message, ReadTimeout() ).
         */
        template<class A2>
        bool ReadMessage( mA::shared_ptr<T[], A2>& message )
        {
            return( readMessagePointer( message, _readTimeout ) );
        }

        /*
         * as the unique_ptr form above, into a vector resized to the message - to
         * 0 on failure. a failed allocation of the vector is not caught here.
         */
        bool ReadMessage( std::vector<T>& message, uint32_t timeout )
        {
            uint32_t begin = mP::kernel::Ticks();
            uint32_t length;

            /*
             * the message is taken under the lock that finds it; one another
             * reader took first sends it back to the wait, with the same
             * deadline
             */
            do
            {
                Lock();
                {
                    length = ( _separators.empty() ) ? 0 : _separators.front();

                    message.resize( length );

                    if( length != 0 )
                    {
                        read( message.data(), length );
                        _separators.erase( _separators.begin() );
                    }

                }
                Unlock();
            }
            while( ( length == 0 ) && waitForMessage( begin, timeout ) );

            return( length != 0 );
        }

        /*
         * as ReadMessage( message, ReadTimeout() ).
         */
        bool ReadMessage( std::vector<T>& message )
        {
            return( ReadMessage( message, _readTimeout ) );
        }

        /*
         * as Read( items, n ), but drops the items - destroyed, unread - and
         * returns how many. Skip( CHANNEL::ALL ) drops all up to the next
         * separator without waiting.
         */
        size_t Skip( size_t n )
        {
            uint32_t begin   = mP::kernel::Ticks();
            uint32_t timeout = _readTimeout;
            uint32_t total   = 0;

            while( total < n )
            {
                uint32_t got;
                bool     finished;

                Lock();
                {
                    finished = !_open;

                    if( !finished )
                    {
                        got      = skip( n - total );
                        finished = readFinishedAfterGot( n - total, got );
                    }
                    else
                    {
                        got = 0;
                    }

                }
                Unlock();

                total += got;

                if( finished || ( total >= n ) )
                {
                    break;
                }

                if( !waitForMore( n - total, begin, timeout ) )
                {
                    break;
                }

            }

            return( total );
        }

        /*
         * remove the last 'n' items from the write end. items already read
         * and items before an active separator cannot be stripped.
         *
         * the items are destroyed, emptied chunks go back to the allocator.
         * never waits. returns how many it removed: fewer than n when fewer were
         * written after the newest separator; 0 when the channel is closed.
         */
        size_t Strip( size_t n )
        {
            using std::min;

            Lock();
            {

                if( !_open )
                {
                    n = 0;
                }
                else
                {
                    /*
                     * items before the newest separator are locked in --
                     * only post-newest-separator items can be stripped.
                     */
                    n = min<size_t>( n, (uint32_t) _itemCount - totalSeparated() );
                }

                for( uint32_t i = 0; i < n; ++i )
                {
                    stripWritechunk();

                    if constexpr ( !std::is_trivially_destructible<T>::value )
                    {
                        _writeChunk_p->items()[--_writeIndex].~T();
                    }
                    else
                    {
                        --_writeIndex;
                    }

                }

                _itemCount -= n;
            }
            Unlock();

            return( n );
        }

        /*
         * observable item count. if separator is set, returns the count up to
         * the separator (what reads can currently see).
         */
        size_t Count()
        {
            uint32_t result;

            Lock();
            {
                result = count();
            }
            Unlock();

            return( result );
        }

        /*
         * returns the effective chunk size of this instance (template default
         * or runtime override).
         */
        size_t ChunkSize() const
        {
            return( _chunkSize );
        }

        /*
         * the timeout, in ticks, of every read and wait that takes none of its
         * own: ReadOne(), Read(), Skip(), Wait() and ReadMessage() without a
         * timeout. its default is mT::timeout::NONE: nothing waits until it is
         * set.
         */
        virtual uint32_t ReadTimeout()
        {
            return( _readTimeout );
        }

        /*
         * sets that timeout, for every reader of the channel, and returns it; it
         * can be changed at any time. a wait that runs already is not affected.
         */
        virtual uint32_t ReadTimeout( uint32_t timeout )
        {
            _readTimeout = timeout;
            return( _readTimeout );
        }

        /*
         * discards every item - destroyed - and every separator; the channel stays
         * open and starts over with a fresh chunk, which without memory the first
         * write fetches. tasks waiting for items keep waiting. nothing happens on
         * a closed channel.
         */
        void Purge()
        {
            Lock();
            {

                if( _open )
                {
                    _separators.clear();

                    skip( CHANNEL::ALL );
                    reset();
                }

            }
            Unlock();
        }

        /*
         * mark current write position as a read boundary. subsequent reads
         * will stop at the oldest outstanding separator. multiple separators
         * queue up in FIFO order. a call that would enqueue a zero-length
         * segment (no writes since last separator) is silently ignored.
         * another task can still write between a Write() and this call:
         * WriteMessage() does both in one step.
         */
        virtual void SetSeparator()
        {
            Lock();
            {
                uint32_t post = (uint32_t) _itemCount - totalSeparated();

                if( post != 0 )
                {
                    _separators.push_back( post );
                }

            }
            Unlock();
        }

        /*
         * drop the oldest separator. if no separators are set, this is a
         * no-op. after the last one is reset, all buffered data is visible
         * to reads again. items of its segment that are still unread join the
         * next segment.
         */
        virtual void ResetSeparator()
        {
            Lock();
            {

                if( !_separators.empty() )
                {
                    _separators.erase( _separators.begin() );
                }

            }
            Unlock();
        }

        /*
         * drop all separators at once: everything buffered is readable as one.
         */
        virtual void ClearSeparators()
        {
            Lock();
            {
                _separators.clear();
            }
            Unlock();
        }

        /*
         * true when at least one separator is set; read under the lock.
         */
        virtual bool HasSeparator() const
        {
            bool result;

            const_cast<channel *>( this )->Lock();
            {
                result = !_separators.empty();
            }
            const_cast<channel *>( this )->Unlock();

            return( result );
        }

        /*
         * how many separators are set; read under the lock.
         */
        virtual size_t SeparatorCount() const
        {
            uint32_t result;

            const_cast<channel *>( this )->Lock();
            {
                result = (uint32_t) _separators.size();
            }
            const_cast<channel *>( this )->Unlock();

            return( result );
        }

    public:
        /*
         * moves every item a read can see now - up to the next separator - into a
         * new array in array, oldest first, and returns how many. never waits; a
         * separator that ends them stays - ResetSeparator() drops it. the old
         * content of array is released first; with nothing to read, or without
         * memory for the array, array is left empty, 0 is returned and the items
         * stay.
         */
        size_t ToArray( mA::unique_ptr<T[]>& array )
        {
            Lock();
            {

                if( array( count() ) != nullptr )
                {
                    read( array.get(), array.elements() );
                }

            }
            Unlock();

            return( array.elements() );
        }

        /*
         * as above, for a shared_ptr.
         */
        size_t ToArray( mA::shared_ptr<T[]>& array )
        {
            Lock();
            {

                if( array( count() ) != nullptr )
                {
                    read( array.get(), array.elements() );
                }

            }
            Unlock();

            return( array.elements() );
        }

        /*
         * as above, into a vector resized to the count. a failed allocation of
         * the vector is not caught here.
         */
        size_t ToArray( std::vector<T>& array )
        {
            Lock();
            {
                uint32_t n = count();

                array.resize( n );
                read( array.data(), n );
            }
            Unlock();

            return( array.size() );
        }

        /*
         * exchanges the contents of the two channels: items, separators, chunk
         * size, read timeout, allocator and open state. takes no lock: neither
         * channel may be in use meanwhile; tasks waiting on one stay with it and
         * are woken when its count of items changes.
         */
        friend void swap( channel& first, channel& second )
        {
            using std::swap;

            swap( first._chunkList,       second._chunkList );
            swap( first._writeChunk_p,    second._writeChunk_p );
            swap( first._readChunk_p,     second._readChunk_p );
            swap( first._writeIndex,      second._writeIndex );
            swap( first._readIndex,       second._readIndex );
            swap( first._separators,      second._separators );
            swap( first._chunkSize,       second._chunkSize );
            swap( first._readTimeout,     second._readTimeout );
            first.swapPolicy( second );

            /*
             * mP::integral cannot be swapped via std::swap directly --
             * transfer values instead.
             */
            uint32_t firstCount  = (uint32_t) first. _itemCount;
            uint32_t secondCount = (uint32_t) second._itemCount;
            first. _itemCount = secondCount;
            second._itemCount = firstCount;

            /*
             * mP::event: toggle via direct assignment of bool state.
             */
            bool firstOpen  = (bool) first ._open;
            bool secondOpen = (bool) second._open;
            first ._open = secondOpen;
            second._open = firstOpen;
        }

    public:
        /*
         * as ReadOne( item ), but the result is lost: item stays unchanged when
         * nothing was read. returns the channel.
         */
        friend channel& operator >> ( channel &s, T& item )       { s.ReadOne( item );  return( s ); }

        /*
         * as WriteOne( item ), but the result is lost. returns the channel.
         */
        friend channel& operator << ( channel &s, const T& item ) { s.WriteOne( item ); return( s ); }

    protected:
        /*
         * chunk_t uses a flexible-array-member-style layout. the actual
         * item storage starts at the end of the struct and its real length
         * is _chunkSize * sizeof(T) bytes. allocate() sizes the allocation
         * accordingly via chunkByteSize().
         */
        struct chunk_t: public ::dll::node<chunk_t>
        {
            alignas( T )
            uint8_t storage[sizeof( T )];

            T* items() noexcept
            {
                return( reinterpret_cast<T*>( storage ) );
            }

            const T* items() const noexcept
            {
                return( reinterpret_cast<const T*>( storage ) );
            }
        };

    protected:
        ::dll::list<chunk_t>            _chunkList;
        mutable mP::integral<uint32_t>  _itemCount;
        chunk_t                        *_writeChunk_p;
        chunk_t                        *_readChunk_p;
        uint32_t                        _writeIndex;
        uint32_t                        _readIndex;
        /*
         * separator FIFO. front() is the oldest marker (reads stop at
         * _separators.front() items from the current read position). each
         * entry stores how many items lie between the previous marker
         * (or read head) and this one. Read/Skip decrements _separators[0].
         */
        std::vector<uint32_t>           _separators;
        uint32_t                        _chunkSize;
        uint32_t                        _readTimeout;
        mP::event                       _open;

    protected:
        /*
         * size in bytes that allocate() must request for a chunk_t whose
         * trailing storage holds _chunkSize items.
         */
        mP_INLINE
        size_t chunkByteSize() const
        {
            return( sizeof( chunk_t ) - sizeof( T ) + _chunkSize * sizeof( T ) );
        }

        /*
         * separator helpers. callers MUST hold the lock.
         */
        mP_INLINE
        uint32_t currentSeparator() const
        {
            return( _separators.empty() ? 0 : _separators.front() );
        }

        mP_INLINE
        uint32_t totalSeparated() const
        {
            uint32_t sum = 0;

            for( uint32_t c : _separators )
            {
                sum += c;
            }

            return( sum );
        }

        /*
         * callers MUST hold the lock.
         */
        mP_INLINE
        uint32_t count() const
        {
            return( _separators.empty() ? (uint32_t) _itemCount : _separators.front() );
        }

        /*
         * returns true if reading cannot make progress right now:
         *   - stream is not open, or
         *   - the head separator has been reached (count == 0)
         * callers MUST hold the lock.
         */
        mP_INLINE
        bool isReadFinished() const
        {
            return( ( !_open ) || ( ( !_separators.empty() ) && ( _separators.front() == 0 ) ) );
        }

        /*
         * determines if a Read/Skip should stop looping after grabbing 'got'
         * items out of 'want' requested.
         * callers MUST hold the lock.
         */
        mP_INLINE
        bool readFinishedAfterGot( uint32_t want, uint32_t got ) const
        {
            /*
             * a separator always caps reads; once we've drained up to it we're
             * done. caller may still block-wait via Wait() explicitly.
             */
            if( !_separators.empty() )
            {
                return( true );
            }

            /*
             * "all" requests never block-wait beyond what's currently present.
             */
            if( want == CHANNEL::ALL )
            {
                return( true );
            }

            return( got == want );
        }

        /*
         * blocks until a read that wants missing more items can go on: until the
         * channel holds that many, or a separator ends the read. it waits for
         * the count to change - for the next item, as a rule - and looks again
         * each time, and once more when the time is up, so that a shorter
         * message ends the wait as well. the count is read and the wait begun
         * under the same lock. the timeout counts from the tick begin, one
         * deadline for the whole read however often it waits: INFINITE waits
         * for good, NONE only looks. returns true when the read can go on,
         * false at the deadline, on a close, or when the waiting task was
         * aborted.
         *
         * NOTE
         * unequal, not the count plus one: a count that drops because another
         * reader took items wakes it as well, and it waits from the new count
         */
        bool waitForMore( uint32_t missing, uint32_t begin, uint32_t timeout )
        {
            bool more;
            bool done;

            do
            {
                Lock();
                {
                    uint32_t have  = (uint32_t) _itemCount;
                    uint32_t total = ( timeout != mT::timeout::INFINITE ) ? mP::kernel::Ticks() - begin : 0;

                    more = ( _open ) && ( ( have >= missing ) || ( !_separators.empty() ) );
                    done = ( more ) || ( !_open ) || ( timeout <= total );

                    if( !done )
                    {
                        mT::result result = _itemCount.WaitUntil( have, mT::integral::unequal, timeout - total );

                        done = ( result != mT::result::OK ) && ( result != mT::result::TIMEOUT );
                    }

                }
                Unlock();
            }
            while( !done );

            return( more );
        }

        /*
         * the body of Read(), with the wait timeout as a parameter. Read()
         * passes the channel's ReadTimeout(), the timed ReadMessage() passes
         * its own -- so a per-call timeout does not have to go through the
         * shared _readTimeout and disturb every other reader. the timeout
         * holds for the whole call, see waitForMore().
         */
        uint32_t readLoop( T items[], uint32_t n, uint32_t timeout )
        {
            uint32_t begin = mP::kernel::Ticks();
            uint32_t total = 0;

            while( total < n )
            {
                uint32_t got;
                bool     finished;

                Lock();
                {
                    finished = !_open;

                    if( !finished )
                    {
                        got      = read( &items[total], n - total );
                        finished = readFinishedAfterGot( n - total, got );
                    }
                    else
                    {
                        got = 0;
                    }

                }
                Unlock();

                total += got;

                if( finished || ( total >= n ) )
                {
                    break;
                }

                /*
                 * wait for more -- may be aborted by Close().
                 */
                if( !waitForMore( n - total, begin, timeout ) )
                {
                    break;
                }

            }

            return( total );
        }

        /*
         * blocks until a whole message is framed at the head: true; false at the
         * deadline, on a close, or when the waiting task was aborted. the head
         * and the count are read and the wait begun under the same lock; it waits
         * for the count to change and looks again each time, and once more when
         * the time is up. the timeout counts from the tick begin, one deadline
         * for the whole read however often it waits: INFINITE waits for good,
         * NONE only looks.
         *
         * the pointer and vector forms need the length BEFORE they can size
         * their array -- the one thing the buffer form never has to know. a
         * frame can only appear together with a write, and WriteMessage()
         * raises _itemCount inside the same lock that pushes the separator,
         * so waiting for the count to change is enough. no polling.
         */
        bool waitForMessage( uint32_t begin, uint32_t timeout )
        {
            bool framed;
            bool done;

            do
            {
                Lock();
                {
                    uint32_t have  = (uint32_t) _itemCount;
                    uint32_t total = ( timeout != mT::timeout::INFINITE ) ? mP::kernel::Ticks() - begin : 0;

                    framed = ( !_separators.empty() ) && ( _separators.front() != 0 );
                    done   = ( framed ) || ( !_open ) || ( timeout <= total );

                    if( !done )
                    {
                        mT::result result = _itemCount.WaitUntil( have, mT::integral::unequal, timeout - total );

                        done = ( result != mT::result::OK ) && ( result != mT::result::TIMEOUT );
                    }

                }
                Unlock();
            }
            while( !done );

            return( framed );
        }

        /*
         * shared by the unique_ptr and shared_ptr forms -- they differ in the
         * carrier type and in nothing else. the message is taken under the lock
         * that finds it; one another reader took first sends it back to the
         * wait, with the same deadline.
         */
        template<class P>
        bool readMessagePointer( P& message, uint32_t timeout )
        {
            uint32_t begin = mP::kernel::Ticks();
            uint32_t length;
            bool     success;

            do
            {
                Lock();
                {
                    length = ( _separators.empty() ) ? 0 : _separators.front();

                    if( success = ( length != 0 ) && ( message( length ) != nullptr ); success )
                    {
                        read( message.get(), length );
                        _separators.erase( _separators.begin() );
                    }
                    else
                    {
                        message.reset();
                    }

                }
                Unlock();
            }
            while( ( length == 0 ) && waitForMessage( begin, timeout ) );

            return( success );
        }

        /*
         * unlocked primitives. callers MUST hold the lock.
         */
        mP_INLINE
        bool writeOne( const T& item )      // false: not written, for want of memory
        {

            if( !firstWritechunk() )
            {
                return( false );
            }

            if constexpr ( std::is_trivially_copyable<T>::value )
            {
                _writeChunk_p->items()[_writeIndex++] = item;
            }
            else
            {
                new ( &_writeChunk_p->items()[_writeIndex++] ) T( item );
            }

            /*
             * without a successor for the chunk it filled, the item was taken back
             */
            if( !updateWritechunk() )
            {
                return( false );
            }

            ++_itemCount;

            return( true );
        }

        /*
         * returns the number of items written: fewer than n only for want of memory
         */
        uint32_t write( const T items[], uint32_t n )
        {

            if( uint32_t cnt = n; cnt != 0 )
            {
                /*
                 * a full chunk keeps its successor: without memory for it
                 * updateWritechunk() takes back the item that filled the chunk,
                 * and the write ends there. cnt then counts what is not written
                 */
                bool next = firstWritechunk();

                if( uint32_t l = ( cnt <= _chunkSize - _writeIndex ) ? cnt : _chunkSize - _writeIndex; ( next ) && ( l != _chunkSize ) )
                {

                    if constexpr ( std::is_trivially_copyable<T>::value )
                    {
                        memcpy( &_writeChunk_p->items()[_writeIndex], items, l * sizeof( T ) );
                    }
                    else
                    {
                        std::uninitialized_copy( &items[0], &items[l], &_writeChunk_p->items()[_writeIndex] );
                    }

                    cnt         -= l;
                    _writeIndex += l;
                    items       += l;

                    if( next = updateWritechunk(); !next )
                    {
                        ++cnt;      // the item taken back is not written
                    }

                }

                /*
                 * ( _writeIndex == 0 ) || ( cnt < _chunkSize ) guaranteed
                 */
                while( ( next ) && ( cnt >= _chunkSize ) )
                {

                    if constexpr ( std::is_trivially_copyable<T>::value )
                    {
                        memcpy( _writeChunk_p->items(), items, _chunkSize * sizeof( T ) );
                    }
                    else
                    {
                        std::uninitialized_copy( &items[0], &items[_chunkSize], &_writeChunk_p->items()[0] );
                    }

                    cnt         -= _chunkSize;
                    _writeIndex  = _chunkSize;
                    items       += _chunkSize;

                    if( next = updateWritechunk(); !next )
                    {
                        ++cnt;      // the item taken back is not written
                    }

                }

                if( ( next ) && ( cnt != 0 ) )
                {
                    /*
                     * _writeIndex == 0 guaranteed
                     */
                    if constexpr ( std::is_trivially_copyable<T>::value )
                    {
                        memcpy( _writeChunk_p->items(), items, cnt * sizeof( T ) );
                    }
                    else
                    {
                        std::uninitialized_copy( &items[0], &items[cnt], &_writeChunk_p->items()[0] );
                    }

                    _writeIndex += cnt;
                    cnt          = 0;
                }

                n -= cnt;

                _itemCount += n;
            }

            return( n );
        }

        mP_INLINE
        void readOne( T& item )
        {

            if constexpr ( std::is_trivially_copyable<T>::value )
            {
                item = _readChunk_p->items()[_readIndex++];
            }
            else
            {
                item = std::move( _readChunk_p->items()[_readIndex] );
                _readChunk_p->items()[_readIndex++].~T();
            }

            --_itemCount;
            if( !_separators.empty() )
            {
                --_separators.front();
            }

            updateReadchunk();
        }

        /*
         * reads up to 'n' items, clamped by available data (and by separator
         * if active). callers MUST hold the lock.
         */
        uint32_t read( T items[], uint32_t n )
        {
            using    std::min;

            uint32_t cnt = min( n, count() );

            if( n = cnt; n != 0 )
            {
                _itemCount -= cnt;
                if( !_separators.empty() )
                {
                    _separators.front() -= cnt;
                }

                if( uint32_t l = ( cnt <= _chunkSize - _readIndex ) ? cnt : _chunkSize - _readIndex; l != _chunkSize )
                {

                    if constexpr ( std::is_trivially_copyable<T>::value )
                    {
                        memcpy( items, &_readChunk_p->items()[_readIndex], l * sizeof( T ) );
                    }
                    else
                    {
                        T *src = &_readChunk_p->items()[_readIndex];
                        std::move( src, src + l, &items[0] );
                        destroyN( src, l );
                    }

                    cnt        -= l;
                    _readIndex += l;
                    items      += l;

                    updateReadchunk();
                }

                /*
                 * ( _readIndex == 0 ) || ( cnt < _chunkSize ) guaranteed
                 */
                while( cnt >= _chunkSize )
                {

                    if constexpr ( std::is_trivially_copyable<T>::value )
                    {
                        memcpy( items, _readChunk_p->items(), _chunkSize * sizeof( T ) );
                    }
                    else
                    {
                        T *src = &_readChunk_p->items()[0];
                        std::move( src, src + _chunkSize, &items[0] );
                        destroyN( src, _chunkSize );
                    }

                    cnt        -= _chunkSize;
                    _readIndex  = _chunkSize;
                    items      += _chunkSize;

                    updateReadchunk();
                }

                if( cnt != 0 )    // redundant, but included for readabilty & sanity
                {
                    /*
                     * _readIndex == 0 guaranteed
                     */
                    if constexpr ( std::is_trivially_copyable<T>::value )
                    {
                        memcpy( items, _readChunk_p->items(), cnt * sizeof( T ) );
                    }
                    else
                    {
                        T *src = &_readChunk_p->items()[0];
                        std::move( src, src + cnt, &items[0] );
                        destroyN( src, cnt );
                    }

                    _readIndex += cnt;
                }

            }

            return( n );
        }

        /*
         * block-wise skip. callers MUST hold the lock.
         */
        uint32_t skip( uint32_t n )
        {
            using    std::min;

            uint32_t cnt = min( n, count() );

            n           = cnt;
            _itemCount -= cnt;

            if( !_separators.empty() )
            {
                _separators.front() -= cnt;
            }

            while( cnt != 0 )
            {
                uint32_t l = min( cnt, _chunkSize - _readIndex );

                if constexpr ( !std::is_trivially_destructible<T>::value )
                {
                    destroyN( &_readChunk_p->items()[_readIndex], l );
                }

                _readIndex += l;
                cnt        -= l;

                updateReadchunk();
            }

            return( n );
        }

    protected:
        /*
         * replacement for std::destroy_n (C++17): destroys n items in place.
         */
        mP_INLINE
        static void destroyN( T *src, uint32_t n )
        {

            for( uint32_t i = 0; i < n; ++i )
            {
                src[i].~T();
            }

        }

        mP_INLINE
        chunk_t *allocate()
        {
            return( (chunk_t *) this->_a( chunkByteSize() ) );
        }

        mP_INLINE
        void deallocate( chunk_t *chunk_p )
        {
            this->_d( (void *) chunk_p );
        }

        /*
         * a full chunk always has a successor, updateReadchunk() relies on that.
         * without memory for it the item that filled the chunk is taken back: the
         * chunk keeps one free place, and false tells the write to end there
         */
        mP_INLINE
        bool updateWritechunk()
        {

            if( _writeIndex == _chunkSize )
            {

                if( chunk_t *chunk_p = allocate(); chunk_p != nullptr )
                {
                    _writeIndex   = 0;
                    _writeChunk_p = chunk_p;
                    _chunkList.AddTail( _writeChunk_p );
                }
                else
                {
                    --_writeIndex;

                    if constexpr ( !std::is_trivially_destructible<T>::value )
                    {
                        _writeChunk_p->items()[_writeIndex].~T();
                    }

                    return( false );
                }

            }

            return( true );
        }

        /*
         * a channel without a chunk - Open() or Purge() found no memory for it -
         * fetches one with its first write. false: there is still none
         */
        mP_INLINE
        bool firstWritechunk()
        {

            if( _writeChunk_p == nullptr )
            {
                _readChunk_p  =
                _writeChunk_p = allocate();

                if( _writeChunk_p == nullptr )
                {
                    return( false );
                }

                _chunkList.AddTail( _writeChunk_p );
            }

            return( true );
        }

        mP_INLINE
        void updateReadchunk()
        {

            if( _readIndex == _chunkSize )
            {
                deallocate( _chunkList.RemoveHead() );  // guaranteed: _readChunk_p == _chunkList.RemoveHead()
                _readChunk_p = _chunkList.GetHead();    // _chunkList is never empty at this point
                _readIndex   = 0;
            }

        }

        mP_INLINE
        void stripWritechunk()
        {

            if( _writeIndex == 0 )
            {
                deallocate( _chunkList.RemoveTail() );
                _writeChunk_p = _chunkList.GetTail();
                _writeIndex   = _chunkSize;
            }

        }

        /*
         * restore the just-opened state: single empty chunk, indices at zero,
         * counters cleared. _open must already be true on entry.
         */
        void reset()
        {
            purgeList( _chunkList );

            _readChunk_p  =
            _writeChunk_p = allocate();
            _writeIndex   =
            _readIndex    = 0;
            _itemCount    = 0;

            /*
             * without memory the channel stays without a chunk, the first write fetches it
             */
            if( _writeChunk_p != nullptr )
            {
                _chunkList.AddTail( _writeChunk_p );
            }

        }

        void purgeList( ::dll::list<chunk_t>& list )
        {

            for( chunk_t *chunk_p = list.RemoveHead(); chunk_p != nullptr; chunk_p = list.RemoveHead() )
            {
                deallocate( chunk_p );
            }

        }

};  // class channel

/*
 * channel<T, A, CHUNKSIZE> - a channel whose chunks come from the policy A and
 * go back to it
 *
 * it is a channel<T, void, CHUNKSIZE> and brings only its constructors, which
 * hand the functions of A to the base, and what comes with them. the policy
 * belongs to the chunks: move and swap with a channel of another policy, also
 * through a channel<T, void, CHUNKSIZE>&, take it along.
 */
template<typename T, class A, size_t CHUNKSIZE>
class channel: public channel<T, void, CHUNKSIZE>
{
    public:
        /*
         * an open channel with chunks of CHUNKSIZE items, as the channel of the
         * default policy; the first chunk is taken from A at once.
         */
        channel()
            : channel( CHUNKSIZE, true )
        {
        }

        /*
         * as channel(), with chunks of chunkSize items; 0 takes CHUNKSIZE. a number
         * goes here, as with the channel of the default policy.
         */
        explicit channel( size_t chunkSize )
            : channel( chunkSize, true )
        {
        }

        /*
         * as channel(), but open only when open is true.
         */
        template<typename B, typename std::enable_if<std::is_same<B, bool>::value, void>::type* = nullptr>
        explicit channel( B open )
            : channel( CHUNKSIZE, open )
        {
        }

        /*
         * a channel with chunks of chunkSize items - 0 takes CHUNKSIZE - opened
         * at once when open is true.
         */
        channel( size_t chunkSize, bool open )
            : channel<T, void, CHUNKSIZE>( chunkSize, open, &A::allocate, &A::deallocate )
        {
        }

        channel( const channel& other )              = delete;
        channel& operator = ( const channel& other ) = delete;

        /*
         * as the move constructor of the channel of the default policy: other is
         * left closed and empty.
         */
        channel( channel&& other )
            : channel( CHUNKSIZE, false )
        {
            swap( *this, other );
        }

        /*
         * exchanges the contents of the two channels, as swap().
         */
        channel& operator = ( channel&& other )
        {
            swap( *this, other );
            return( *this );
        }

        /*
         * as swap() of the channel of the default policy. two channels of the policy
         * A need a swap() of their own: std::swap() would match them better.
         */
        friend void swap( channel& first, channel& second )
        {
            swap( static_cast<channel<T, void, CHUNKSIZE>&>( first ),
                  static_cast<channel<T, void, CHUNKSIZE>&>( second ) );
        }

};

/*
 * single threaded implementations
 */
namespace sta
{

    /*
     * single threaded channel. same feature set as mA::channel but without
     * internal locking: Lock() and Unlock() do nothing, in its own calls as
     * well. the template parameters are those of mA::channel.
     *
     * WARNING: must not be used from multiple tasks concurrently - also not
     * by a task that only writes while another reads: a write and a read
     * both change the list of chunks. an sta::channel binds to an
     * mA::channel& and to an IChannel<T>& and stays without a lock there.
     */
    template<typename T, class A = void, size_t CHUNKSIZE = CHANNEL::DEFAULT_CHUNKSIZE>
    class channel;

    template<typename T, size_t CHUNKSIZE>
    class channel<T, void, CHUNKSIZE>: public mA::channel<T, void, CHUNKSIZE>
    {
        public:
            /*
             * as mA::channel(), without a lock.
             */
            channel()
                : mA::channel<T, void, CHUNKSIZE>()
            {
            }

            /*
             * as mA::channel( chunkSize ): a number goes here, as there.
             */
            explicit channel( size_t chunkSize )
                : mA::channel<T, void, CHUNKSIZE>( chunkSize )
            {
            }

            /*
             * as mA::channel( open ), a template that takes only a bool as well.
             */
            template<typename B, typename std::enable_if<std::is_same<B, bool>::value, void>::type* = nullptr>
            explicit channel( B open )
                : mA::channel<T, void, CHUNKSIZE>( open )
            {
            }

            /*
             * as mA::channel( chunkSize, open ).
             */
            channel( size_t chunkSize, bool open )
                : mA::channel<T, void, CHUNKSIZE>( chunkSize, open )
            {
            }

        protected:
            /*
             * as above, with the chunks taken from a and given back to d: the
             * constructors of sta::channel<T, A, CHUNKSIZE> hand over the functions
             * of A.
             */
            channel( size_t chunkSize, bool open, allocator_t a, deallocator_t d )
                : mA::channel<T, void, CHUNKSIZE>( chunkSize, open, a, d )
            {
            }

        public:
            channel( const channel& other )              = delete;
            channel& operator = ( const channel& other ) = delete;

            /*
             * as the move constructor of mA::channel.
             */
            channel( channel&& other )
                : mA::channel<T, void, CHUNKSIZE>( CHUNKSIZE, false )
            {
                swap( *this, other );
            }

            /*
             * as the move assignment of mA::channel: exchanges the contents.
             */
            channel& operator = ( channel&& other )
            {
                swap( *this, other );
                return( *this );
            }

            /*
             * does nothing: an sta::channel has no lock, and its own calls take
             * none either.
             */
            virtual void Lock()
            {   // nothing to do
            }

            /*
             * does nothing.
             */
            virtual void Unlock()
            {   // nothing to do
            }

        public:
            /*
             * as swap() of mA::channel.
             */
            friend void swap( channel& first, channel& second )
            {
                swap( static_cast<mA::channel<T, void, CHUNKSIZE>&>( first ),
                      static_cast<mA::channel<T, void, CHUNKSIZE>&>( second ) );
            }

        public:
            /*
             * as the operator of mA::channel.
             */
            friend channel& operator >> ( channel &s, T& item )       { s.ReadOne( item );  return( s ); }

            /*
             * as the operator of mA::channel.
             */
            friend channel& operator << ( channel &s, const T& item ) { s.WriteOne( item ); return( s ); }
    };

    /*
     * sta::channel<T, A, CHUNKSIZE> - a sta::channel whose chunks come from the
     * policy A and go back to it. it is a sta::channel<T, void, CHUNKSIZE> and
     * brings only its constructors, as the one of mA:: does: code written for the
     * default policy takes it as a sta::channel and as a mA::channel.
     */
    template<typename T, class A, size_t CHUNKSIZE>
    class channel: public channel<T, void, CHUNKSIZE>
    {
        public:
            /*
             * as sta::channel of the default policy, with the first chunk from A.
             */
            channel()
                : channel( CHUNKSIZE, true )
            {
            }

            /*
             * as channel(), with chunks of chunkSize items; a number goes here.
             */
            explicit channel( size_t chunkSize )
                : channel( chunkSize, true )
            {
            }

            /*
             * as channel(), but open only when open is true.
             */
            template<typename B, typename std::enable_if<std::is_same<B, bool>::value, void>::type* = nullptr>
            explicit channel( B open )
                : channel( CHUNKSIZE, open )
            {
            }

            /*
             * a channel with chunks of chunkSize items - 0 takes CHUNKSIZE - opened
             * at once when open is true.
             */
            channel( size_t chunkSize, bool open )
                : channel<T, void, CHUNKSIZE>( chunkSize, open, &A::allocate, &A::deallocate )
            {
            }

            channel( const channel& other )              = delete;
            channel& operator = ( const channel& other ) = delete;

            /*
             * as the move constructor of mA::channel.
             */
            channel( channel&& other )
                : channel( CHUNKSIZE, false )
            {
                swap( *this, other );
            }

            /*
             * as the move assignment of mA::channel: exchanges the contents.
             */
            channel& operator = ( channel&& other )
            {
                swap( *this, other );
                return( *this );
            }

            /*
             * as swap() of mA::channel.
             */
            friend void swap( channel& first, channel& second )
            {
                swap( static_cast<channel<T, void, CHUNKSIZE>&>( first ),
                      static_cast<channel<T, void, CHUNKSIZE>&>( second ) );
            }

    };

};  // namespace sta

/**
 * namespace end
 *******************************************************************************
 */
};  // namespace mA
};  // namespace microPlasma

#endif
