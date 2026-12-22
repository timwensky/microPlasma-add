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
 * microPlasma add-on: mA::stream
 *
 ******************************************************************************/
#ifndef __mA_stream_HPP__
#define __mA_stream_HPP__

/**
 * include files
 *******************************************************************************
 */
#include <atomic>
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
namespace STREAM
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
 * IStream - the interface of a stream of items: "some FIFO", without its chunk
 * size, its allocator or its locking
 *
 * T is the type of the items. mA::stream and sta::stream implement it, so a
 * producer or a consumer written against IStream<T>& works with either. such a
 * reference promises no locking - that comes from the concrete type: mA::stream
 * locks every call, sta::stream none. a stream never waits: an empty one reads
 * nothing, at once, and a write takes what memory allows.
 */
template<typename T>
class IStream
{
    public:
        /*
         * the concrete streams have a virtual destructor; without one HERE,
         * deleting through an IStream<T>* runs none of them and leaks every
         * chunk. the vtable exists anyway
         */
        virtual ~IStream() = default;

        /*
         * appends a copy of item, without waiting. true: the item is in the stream.
         * false: it is not, for want of memory, and Failed() is set.
         */
        virtual bool     WriteOne( const T& item )            = 0;

        /*
         * appends copies of the n items, items[0] first, without waiting. returns
         * how many it took: n, or fewer for want of memory - then the first ones,
         * and Failed() is set.
         */
        virtual size_t   Write( const T items[], size_t n )   = 0;

        /*
         * takes the oldest item into item, without waiting. true: there was one.
         * false: the stream is empty, and item is unchanged.
         */
        virtual bool     ReadOne( T& item )                   = 0;

        /*
         * takes up to n of the oldest items into items, the oldest into items[0],
         * without waiting. returns how many: fewer than n when the stream holds
         * fewer, 0 when it is empty. items behind the returned count are unchanged.
         */
        virtual size_t   Read( T items[], size_t n )          = 0;

        /*
         * removes up to n of the oldest items unread, without waiting. returns how
         * many: fewer than n when the stream holds fewer; STREAM::ALL takes all.
         */
        virtual size_t   Skip( size_t n )                     = 0;

        /*
         * removes every item and clears Failed().
         */
        virtual void     Purge()                              = 0;

        /*
         * how many items it holds now; 0 here, for an implementation without a
         * count.
         */
        virtual size_t   Count() const { return( 0 ); }

        /*
         * true when a write took fewer items than it was given, for want of memory.
         * it stays set until Purge(), so whoever hands the stream on - into a file,
         * say - can tell a whole stream from one with a gap. false here, for an
         * implementation that cannot fail.
         */
        virtual bool     Failed() const { return( false ); }

        /*
         * takes the lock of the stream, so that several calls are one step; does
         * nothing here, for an implementation without a lock.
         */
        virtual void     Lock()   { }

        /*
         * releases it; does nothing here.
         */
        virtual void     Unlock() { }

    public:
        /*
         * as WriteOne( *item_p ), for a pointer to T or to a class derived from T.
         * a template: no U can be deduced from 0 or nullptr, so a number - 0 too -
         * goes to WriteOne( const T& ).
         */
        template<typename U, typename = std::enable_if_t<std::is_convertible<const U *, const T *>::value>>
        bool WriteOne( const U *item_p ) { return( WriteOne( *item_p ) ); }

        /*
         * as ReadOne( *item_p ).
         */
        bool ReadOne( T *item_p )        { return( ReadOne( *item_p ) ); }

};

/*
 * stream - an unbounded FIFO of items in chunks, for several tasks (the multi
 * threaded implementation)
 *
 * T is the type of the items, CHUNKSIZE the number of items per chunk unless
 * the constructor names another, A the allocator policy the chunks come from:
 * A = void takes them from the global operator new/delete, which the kernel
 * routes to its heap. a stream of another policy, stream<T, A, CHUNKSIZE>, is a
 * stream<T, void, CHUNKSIZE> and brings only its constructors: code written for
 * the default policy takes a stream of every policy. a write that fills a chunk
 * takes the next one, a read that drains a chunk gives it back. items are
 * copied in and moved out; their constructors and destructors run.
 *
 * a stream never waits. an empty stream reads nothing, at once. a write that
 * finds no memory for a chunk takes the items that fit and says so: Write()
 * returns how many it took, WriteOne() false, and Failed() stays set until
 * Purge(). a full chunk always keeps its successor: a write that finds no
 * memory for it gives back the item that filled the chunk and ends there.
 *
 * every call takes the stream's own mP::lock for its duration, so tasks can
 * share a stream; Count(), Failed() and a read of an empty stream go without
 * it. sta::stream is the same without any locking.
 *
 * the chunk size is a member of every stream, also with the default: CHUNKSIZE
 * is the default of the constructor and a part of the type, no constant the
 * compiler could fold into the arithmetic of the chunks.
 *
 * _count is atomic for:
 *   - lockfree Count() reads
 *   - lockfree fast-path early-out in ReadOne/Read/Skip when stream is empty
 *
 * memory ordering:
 *   - writers publish data via release-store to _count after writing chunks
 *   - readers use relaxed load for the fast-path check (still need lock for
 *     actual data access, so no acquire needed on the empty-check itself)
 *   - internal helpers (writeOne/write/readOne/read/skip) are called under
 *     lock and use relaxed+release for the final _count update
 */
template<typename T, class A = void, size_t CHUNKSIZE = STREAM::DEFAULT_CHUNKSIZE>
class stream;

template<typename T, size_t CHUNKSIZE>
class stream<T, void, CHUNKSIZE>: public mA::IStream<T>, public allocator<void>
{
    /*
     * _count must be truly lock-free. on targets without LDREX/STREX
     * (e.g. Cortex-M0/M0+/M23) std::atomic<uint32_t> would fall back to
     * a library-level lock, which defeats the whole point and could also
     * deadlock in interrupt context. supported cores include
     * Cortex-M3/M4/M7/M33/M55 and all Cortex-A/R.
     */
    static_assert( std::atomic<uint32_t>::is_always_lock_free,
                   "mA::stream requires lock-free std::atomic<uint32_t>; "
                   "target core lacks hardware atomic RMW (e.g. LDREX/STREX)" );

    static_assert( CHUNKSIZE > 0,
                   "mA::stream CHUNKSIZE template parameter must be > 0" );

    public:
        /*
         * creates an empty stream with chunks of CHUNKSIZE items and takes its
         * first chunk from A at once; without memory it starts without one, and
         * the first write fetches it.
         */
        stream()
            : stream( CHUNKSIZE )
        {
        }

        /*
         * as stream(), with chunks of chunkSize items; falls back to CHUNKSIZE if
         * chunkSize is 0.
         */
        explicit stream( size_t chunkSize )
            : stream( chunkSize, mT::create::NONE )
        {
        }

    protected:
        /*
         * as stream( chunkSize ), with the lock of the stream made as create says:
         * mT::create::SHORT_LIVED for a derived stream that never takes it.
         */
        stream( size_t chunkSize, mT::create create )
            : stream( chunkSize, create, &::operator new, &::operator delete )
        {
        }

        /*
         * as above, with the chunks taken from a and given back to d: the
         * constructors of stream<T, A, CHUNKSIZE> hand over the functions of A.
         */
        stream( size_t chunkSize, mT::create create, allocator_t a, deallocator_t d )
            : _count       ( 0 ),
              _writeChunk_p( nullptr ),
              _readChunk_p ( nullptr ),
              _writeIndex  ( 0 ),
              _readIndex   ( 0 ),
              _chunkSize   ( chunkSize ? chunkSize : CHUNKSIZE ),
              _failed      ( false ),
              _lock        ( create )
        {
            setPolicy( a, d );

            _readChunk_p  =
            _writeChunk_p = allocate();

            /*
             * without memory the stream starts without a chunk, the first write fetches it
             */
            if( _writeChunk_p != nullptr )
            {
                _chunkList.AddTail( _writeChunk_p );
            }

        }

    public:
        /*
         * destroys the items still in the stream and gives every chunk back to A.
         */
        virtual ~stream()
        {

            if constexpr ( !std::is_trivially_destructible<T>::value )
            {
                skip( STREAM::ALL );
            }

            purgeList( _chunkList );
        }

        stream( const stream& other )              = delete;
        stream& operator = ( const stream& other ) = delete;

        /*
         * takes over the items of other, with its chunk size and Failed(); other is
         * left as stream() makes a stream: empty, with chunks of CHUNKSIZE items.
         * it delegates to the default ctor first, so *this is in a valid state
         * before swapping with other. takes no lock: other must not be in use by
         * another task meanwhile.
         */
        stream( stream&& other )
            : stream()
        {
            swap( *this, other );
        }

        /*
         * exchanges the items with other, with chunk size and Failed(): other then
         * holds what this stream held. takes no lock: neither stream may be in use
         * by another task meanwhile.
         */
        stream& operator = ( stream&& other )
        {
            swap( *this, other );
            return( *this );
        }

        /*
         * appends a copy of item, under the lock, without waiting for room. true:
         * the item is in the stream. false: no memory for a chunk - the first one,
         * or the one that must follow the chunk the item would fill; the item is
         * not taken, and Failed() is set.
         */
        virtual bool WriteOne( const T& item )
        {
            bool written;

            Lock();
            {
                written = writeOne( item );
            }
            Unlock();

            return( written );
        }

        /*
         * as WriteOne( *item_p ), for a pointer to T. the form of IStream is hidden
         * here by WriteOne( const T& ); a template brings it back where a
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
         * appends copies of the n items, items[0] first, under the lock, without
         * waiting for room. returns how many it took: n, or fewer when a chunk
         * found no memory - then the first ones, and Failed() is set.
         */
        virtual size_t Write( const T items[], size_t n )
        {
            Lock();
            {
                n = write( items, n );
            }
            Unlock();

            return( n );
        }

        /*
         * moves the oldest item into item, under the lock, and gives a drained
         * chunk back to A. true: there was one. false: the stream is empty, item
         * is unchanged - at once, without the lock.
         */
        bool ReadOne( T& item )
        {
            /*
             * lockfree fast-path: if empty, skip the lock altogether.
             * relaxed is sufficient here -- if we see 0 we return false;
             * if we see >0 we take the lock and re-check under it.
             */
            if( _count.load( std::memory_order_relaxed ) == 0 )
            {
                return( false );
            }

            bool success;

            Lock();
            {
                success = readOne( item );
            }
            Unlock();

            return( success );
        }

        /*
         * as ReadOne( *item_p ).
         */
        bool ReadOne( T *item_p )
        {
            return( ReadOne( *item_p ) );
        }

        /*
         * moves up to n of the oldest items into items, the oldest into items[0],
         * under the lock, and gives drained chunks back to A. returns how many:
         * fewer than n when the stream holds fewer; n 0 or an empty stream return
         * 0 at once, without the lock. items behind the returned count are
         * unchanged.
         */
        size_t Read( T items[], size_t n )
        {

            if( ( n == 0 ) || ( _count.load( std::memory_order_relaxed ) == 0 ) )
            {
                return( 0 );
            }

            uint32_t result;

            Lock();
            {
                result = read( items, n );
            }
            Unlock();

            return( result );
        }

        /*
         * removes up to n of the oldest items unread - their destructors run -
         * under the lock, and gives drained chunks back to A. returns how many:
         * fewer than n when the stream holds fewer, STREAM::ALL takes all; n 0 or
         * an empty stream return 0 at once, without the lock.
         */
        size_t Skip( size_t n )
        {

            if( ( n == 0 ) || ( _count.load( std::memory_order_relaxed ) == 0 ) )
            {
                return( 0 );
            }

            uint32_t result;

            Lock();
            {
                result = skip( n );
            }
            Unlock();

            return( result );
        }

        /*
         * how many items it holds now, read without the lock. acquire-load
         * ensures that if caller sees N items, the corresponding writes have
         * happened-before -- relevant if caller wants to use Count() to size a
         * buffer before a locked Read(), which may find more by then, or fewer
         * if another task reads as well.
         */
        size_t Count() const
        {
            return( _count.load( std::memory_order_acquire ) );
        }

        /*
         * true when a write, WriteOne() included, took fewer items than it was
         * given, for want of memory, since the stream was made or last purged;
         * read without the lock.
         */
        bool Failed() const
        {
            return( _failed.load( std::memory_order_relaxed ) );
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
         * removes every item - their destructors run - and gives every chunk back
         * to A, under the lock, then takes a fresh first chunk: Count() is 0 and
         * Failed() false afterwards. without memory for the fresh chunk the stream
         * is left without one, and the first write fetches it.
         */
        void Purge()
        {
            Lock();
            {

                if constexpr ( !std::is_trivially_destructible<T>::value )
                {
                    skip( STREAM::ALL );
                }

                reset();
            }
            Unlock();
        }

        /*
         * takes the stream's lock - an mP::lock: recursive, with priority
         * inheritance, without a timeout; waits while another task holds it.
         * every call of the stream takes it for itself; a task that holds it
         * across several calls makes them one step. it is broken when its owner is
         * blocked and another task asks for it, see mP::lock.
         */
        virtual void Lock()
        {
            _lock.Lock();
        }

        /*
         * releases the lock, once for every Lock().
         */
        virtual void Unlock()
        {
            _lock.Unlock();
        }

    public:
        /*
         * moves every item into array, under the lock: array gets a new block of
         * Count() items from its own allocator - what it held is released first -
         * and the stream is empty afterwards. returns how many items array holds:
         * 0 for an empty stream, and 0 when the block found no memory; array is
         * empty then, and in the latter case the items stay in the stream.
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
         * as above, for a shared_ptr: it lets go of its former block, which lives
         * on while other pointers share it.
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
         * moves every item into array, under the lock, resized to Count() - what it
         * held is overwritten - and the stream is empty afterwards. returns
         * array.size(). the vector's allocation is not checked: it needs room for
         * Count() items.
         */
        size_t ToArray( std::vector<T>& array )
        {
            Lock();
            {
                uint32_t cnt = count();

                array.resize( cnt );
                read( array.data(), cnt );
            }
            Unlock();

            return( array.size() );
        }

        /*
         * exchanges the contents of the two streams - items, chunks together with
         * their policy, chunk size and Failed() - but not their locks. takes
         * neither lock: neither stream may be in use by another task meanwhile.
         */
        friend void swap( stream& first, stream& second )
        {
            using std::swap;

            /*
             * atomic members cannot be swapped via std::swap directly.
             * both streams are being mutated exclusively by the swapping thread
             * here (move ctor / move assign), so relaxed load/store is fine.
             */
            uint32_t countA = first ._count.load( std::memory_order_relaxed );
            uint32_t countB = second._count.load( std::memory_order_relaxed );
            first ._count.store( countB, std::memory_order_relaxed );
            second._count.store( countA, std::memory_order_relaxed );

            bool failedA = first ._failed.load( std::memory_order_relaxed );
            bool failedB = second._failed.load( std::memory_order_relaxed );
            first ._failed.store( failedB, std::memory_order_relaxed );
            second._failed.store( failedA, std::memory_order_relaxed );

            swap( first._chunkList,      second._chunkList );
            swap( first._writeChunk_p,   second._writeChunk_p );
            swap( first._readChunk_p,    second._readChunk_p );
            swap( first._writeIndex,     second._writeIndex );
            swap( first._readIndex,      second._readIndex );
            swap( first._chunkSize,      second._chunkSize );
            first.swapPolicy( second );
        }

    public:
        /*
         * as s.ReadOne( item ), returning s: an empty stream leaves item unchanged
         * and reports nothing.
         */
        friend stream& operator >> ( stream &s, T& item )       { s.ReadOne( item );  return( s ); }

        /*
         * as s.WriteOne( item ), returning s: an item not taken for want of memory
         * shows only in Failed().
         */
        friend stream& operator << ( stream &s, const T& item ) { s.WriteOne( item ); return( s ); }

    protected:
        /*
         * chunk_t uses a flexible-array-member-style layout. the actual
         * item storage starts at the end of the struct and its real length
         * is _chunkSize * sizeof(T) bytes. allocate() sizes the allocation
         * accordingly via chunkByteSize().
         *
         * the struct is aligned to T to ensure items() returns a valid
         * pointer regardless of where the allocator placed the chunk.
         */
        struct chunk_t: public ::dll::node<chunk_t>
        {
            /*
             * placeholder; the trailing real storage has _chunkSize * sizeof(T)
             * bytes and is accessed via items().
             */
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
        ::dll::list<chunk_t>  _chunkList;
        std::atomic<uint32_t> _count;
        chunk_t              *_writeChunk_p;
        chunk_t              *_readChunk_p;
        uint32_t              _writeIndex;
        uint32_t              _readIndex;
        uint32_t              _chunkSize;
        std::atomic<bool>     _failed;
        mP::lock              _lock;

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
         * relaxed count read for use under _lock -- we already have mutex
         * synchronization, so no atomic ordering needed.
         */
        mP_INLINE
        uint32_t count() const
        {
            return( _count.load( std::memory_order_relaxed ) );
        }

        /*
         * unlocked primitives. callers MUST hold _lock.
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

            /*
             * release: publishes the write above to any thread that later
             * observes _count via acquire-load.
             */
            _count.fetch_add( 1, std::memory_order_release );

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

                /*
                 * release: publishes all chunk writes above.
                 */
                _count.fetch_add( n, std::memory_order_release );
            }

            return( n );
        }

        mP_INLINE
        bool readOne( T& item )
        {
            /*
             * re-check under lock: the fast-path outside the lock used relaxed,
             * so we might have seen >0 racily. also Write() could have changed
             * state between fast-path and lock acquisition.
             */
            if( count() == 0 )
            {
                return( false );
            }

            if constexpr ( std::is_trivially_copyable<T>::value )
            {
                item = _readChunk_p->items()[_readIndex++];
            }
            else
            {
                item = std::move( _readChunk_p->items()[_readIndex] );
                _readChunk_p->items()[_readIndex++].~T();
            }

            /*
             * relaxed: the lock release will establish the necessary ordering
             * for any subsequent observer.
             */
            _count.fetch_sub( 1, std::memory_order_relaxed );

            updateReadchunk();

            return( true );
        }

        uint32_t read( T items[], uint32_t n )
        {
            using    std::min;
            uint32_t cnt = min( n, count() );

            if( n = cnt; n != 0 )
            {
                _count.fetch_sub( cnt, std::memory_order_relaxed );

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

        uint32_t skip( uint32_t n )
        {
            using    std::min;
            uint32_t cnt = min( n, count() );

            n = cnt;
            _count.fetch_sub( cnt, std::memory_order_relaxed );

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

                    _failed.store( true, std::memory_order_relaxed );

                    return( false );
                }

            }

            return( true );
        }

        /*
         * a stream without a chunk - construction or Purge() found no memory for
         * it - fetches one with its first write. false: there is still none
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
                    _failed.store( true, std::memory_order_relaxed );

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

        void reset()
        {
            purgeList( _chunkList );
            
            _readChunk_p  = 
            _writeChunk_p = allocate();
            _writeIndex   =
            _readIndex    = 0;

            _count.store( 0, std::memory_order_relaxed );
            _failed.store( false, std::memory_order_relaxed );

            /*
             * without memory the stream stays without a chunk, the first write fetches it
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

};  // class stream


/*
 * stream<T, A, CHUNKSIZE> - a stream whose chunks come from the policy A and go
 * back to it
 *
 * it is a stream<T, void, CHUNKSIZE> and brings only its constructors, which
 * hand the functions of A to the base, and what comes with them. the policy
 * belongs to the chunks: move and swap with a stream of another policy, also
 * through a stream<T, void, CHUNKSIZE>&, take it along.
 */
template<typename T, class A, size_t CHUNKSIZE>
class stream: public stream<T, void, CHUNKSIZE>
{
    public:
        /*
         * creates an empty stream with chunks of CHUNKSIZE items, as the stream of
         * the default policy, and takes its first chunk from A at once.
         */
        stream()
            : stream( CHUNKSIZE )
        {
        }

        /*
         * as stream(), with chunks of chunkSize items; falls back to CHUNKSIZE if
         * chunkSize is 0.
         */
        explicit stream( size_t chunkSize )
            : stream( chunkSize, mT::create::NONE )
        {
        }

    protected:
        /*
         * as stream( chunkSize ), with the lock of the stream made as create says.
         */
        stream( size_t chunkSize, mT::create create )
            : stream<T, void, CHUNKSIZE>( chunkSize, create, &A::allocate, &A::deallocate )
        {
        }

    public:
        stream( const stream& other )              = delete;
        stream& operator = ( const stream& other ) = delete;

        /*
         * takes over the items of other, which is left empty. it delegates to the
         * default ctor first, so other is left with a chunk of A.
         */
        stream( stream&& other )
            : stream()
        {
            swap( *this, other );
        }

        /*
         * exchanges the items with other, as the stream of the default policy.
         */
        stream& operator = ( stream&& other )
        {
            swap( *this, other );
            return( *this );
        }

        /*
         * as swap() of the stream of the default policy. two streams of the policy A
         * need a swap() of their own: std::swap() would match them better.
         */
        friend void swap( stream& first, stream& second )
        {
            swap( static_cast<stream<T, void, CHUNKSIZE>&>( first ),
                  static_cast<stream<T, void, CHUNKSIZE>&>( second ) );
        }

};


/*
 * single threaded implementations
 *
 * sta::stream - mA::stream without locking: Lock() and Unlock() do nothing,
 * so no call takes a lock. for a stream that one task uses alone, or whose
 * users hold a lock of their own around it. everything else - the template
 * parameters, the chunks, Failed() - is as in mA::stream. sta stands for
 * single threaded, not for static. the lock it inherits from mA::stream and
 * never takes is made mT::create::SHORT_LIVED, in the dynamic part of the
 * kernel heap, as for an object that comes and goes.
 */
namespace sta
{
    template<typename T, class A = void, size_t CHUNKSIZE = STREAM::DEFAULT_CHUNKSIZE>
    class stream;

    template<typename T, size_t CHUNKSIZE>
    class stream<T, void, CHUNKSIZE>: public mA::stream<T, void, CHUNKSIZE>
    {
        public:
            /*
             * as mA::stream().
             */
            stream()
                : stream( CHUNKSIZE )
            {
            }

            /*
             * as mA::stream( chunkSize ).
             */
            explicit stream( size_t chunkSize )
                : mA::stream<T, void, CHUNKSIZE>( chunkSize, mT::create::SHORT_LIVED )
            {
            }

        protected:
            /*
             * as stream( chunkSize ), with the chunks taken from a and given back to
             * d: the constructors of sta::stream<T, A, CHUNKSIZE> hand over the
             * functions of A.
             */
            stream( size_t chunkSize, allocator_t a, deallocator_t d )
                : mA::stream<T, void, CHUNKSIZE>( chunkSize, mT::create::SHORT_LIVED, a, d )
            {
            }

        public:
            stream( const stream& other )              = delete;
            stream& operator = ( const stream& other ) = delete;

            /*
             * as the move constructor of mA::stream: takes over the items of other,
             * which is left empty. it delegates to the default ctor first, so *this
             * is in a valid state before swapping with other.
             */
            stream( stream&& other )
                : stream()
            {
                swap( *this, other );
            }

            /*
             * as the move assignment of mA::stream: exchanges the items with other.
             */
            stream& operator = ( stream&& other )
            {
                swap( *this, other );
                return( *this );
            }

            /*
             * does nothing: a sta::stream does not lock.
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
             * as swap() of mA::stream.
             */
            friend void swap( stream& first, stream& second )
            {
                swap( static_cast<mA::stream<T, void, CHUNKSIZE>&>( first ),
                      static_cast<mA::stream<T, void, CHUNKSIZE>&>( second ) );
            }

        public:
            /*
             * as s.ReadOne( item ), returning s: an empty stream leaves item
             * unchanged and reports nothing.
             */
            friend stream& operator >> ( stream &s, T& item )       { s.ReadOne( item );  return( s ); }

            /*
             * as s.WriteOne( item ), returning s: an item not taken for want of
             * memory shows only in Failed().
             */
            friend stream& operator << ( stream &s, const T& item ) { s.WriteOne( item ); return( s ); }
    };

    /*
     * sta::stream<T, A, CHUNKSIZE> - a sta::stream whose chunks come from the
     * policy A and go back to it. it is a sta::stream<T, void, CHUNKSIZE> and
     * brings only its constructors, as the one of mA:: does: code written for the
     * default policy takes it as a sta::stream and as a mA::stream.
     */
    template<typename T, class A, size_t CHUNKSIZE>
    class stream: public stream<T, void, CHUNKSIZE>
    {
        public:
            /*
             * as sta::stream of the default policy, with the first chunk from A.
             */
            stream()
                : stream( CHUNKSIZE )
            {
            }

            /*
             * as stream(), with chunks of chunkSize items; falls back to CHUNKSIZE
             * if chunkSize is 0.
             */
            explicit stream( size_t chunkSize )
                : stream<T, void, CHUNKSIZE>( chunkSize, &A::allocate, &A::deallocate )
            {
            }

            stream( const stream& other )              = delete;
            stream& operator = ( const stream& other ) = delete;

            /*
             * as the move constructor of mA::stream<T, A, CHUNKSIZE>.
             */
            stream( stream&& other )
                : stream()
            {
                swap( *this, other );
            }

            /*
             * as the move assignment of mA::stream: exchanges the items with other.
             */
            stream& operator = ( stream&& other )
            {
                swap( *this, other );
                return( *this );
            }

            /*
             * as swap() of mA::stream.
             */
            friend void swap( stream& first, stream& second )
            {
                swap( static_cast<stream<T, void, CHUNKSIZE>&>( first ),
                      static_cast<stream<T, void, CHUNKSIZE>&>( second ) );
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
