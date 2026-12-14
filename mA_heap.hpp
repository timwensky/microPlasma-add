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
 * microPlasma add-on: mA::heap
 *
 ******************************************************************************/
#ifndef __mA_heap_HPP__
#define __mA_heap_HPP__

/**
 * include files
 *******************************************************************************
 */
#include <algorithm>
#include <cstring>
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
 * heap — managed memory region with malloc/free/realloc/calloc,
 *        optional garbage collection, typed object allocation
 *        and built-in RAM selftests.
 *******************************************************************
 *
 * PURPOSE:
 * Wraps a user-supplied contiguous block of memory and provides a
 * fully managed heap on top of it: a heap of its own for a
 * subsystem - in external RAM, in a section of its own in the
 * linker configuration, or walled off so that its fragmentation
 * cannot reach anything else. The region is handed to this class
 * once and then served through malloc/free style operations. The
 * kernel's own heap is not an mA::heap.
 *
 * GARBAGE COLLECTION
 * The kind of garbage collector is NOT chosen here. It is fixed
 * system wide at compile time by mP_GARBAGE_COLLECTION, which
 * selects which class mC::heap::gc actually is:
 *   0            no gc class exists at all; free() frees
 *                immediately and the ctor argument below is
 *                accepted but ignored
 *   n (bytes)    deferred free; free() parks blocks, the idle
 *                task releases them. this variant is the only
 *                one that honours a byte cap
 *   UINT32_MAX   recycle mode; malloc() first tries to reclaim
 *                from the gc before touching the heap, which
 *                reduces fragmentation for churny workloads.
 *                this variant discards any byte cap
 *
 * The ctor / operator() argument named garbageCollection is a
 * per instance refinement WITHIN the selected kind, not a mode
 * selector:
 *   0            this instance runs without a gc, free() frees
 *                immediately - regardless of the global switch
 *   otherwise    byte cap at which add() collects synchronously.
 *                only the n (bytes) variant evaluates it, the
 *                recycle variant discards it (see the (void) max
 *                in mC::heap::gc). the default UINT32_MAX
 *                therefore means "no cap", NOT "recycle mode":
 *                such an instance is drained by the idle task
 *                only. pass an explicit value to get a cap.
 *
 * In both non-zero modes, a failing heapAlloc() triggers an
 * emergency cleanup that drains the gc and retries once.
 *
 * THREAD-SAFETY:
 * malloc/free/realloc/calloc/objalloc/objfree/available are
 * serialized via LockScheduler. reinitialize() and the selftest
 * functions are NOT serialized and MUST only be called while the
 * system is quiescent -- see "SELFTEST CONTRACT" below.
 *
 * OBJECT ALLOCATION:
 * objalloc<T>(...) allocates and constructs one or more T objects
 * on the heap and prefixes them with a small header that records
 * the count, the element size and a type-erased destructor. A
 * later call to objfree(p) walks this header backwards, invokes
 * each object's destructor, and frees the underlying block.
 *
 * The header layout is:
 *   [ n ][ sizeof(T) ][ dtor ][ T[0] ... T[n-1] ]
 *
 * Historical note: objalloc predates the mA::unique_ptr family. It
 * remains useful because it operates on a concrete heap instance
 * and does not require an allocator template parameter, which
 * complements -- rather than duplicates -- the smart pointer API.
 *
 * SELFTEST CONTRACT (memtest / randomtest / allmemtest):
 * These functions are DESTRUCTIVE. They overwrite the entire heap
 * region, including the heap header and every allocated block.
 * They MUST only be invoked when:
 *   - the heap is empty (no live allocations), AND
 *   - no other code path can concurrently touch the heap.
 * The typical call sites are boot-time power-on selftest and
 * scheduled offline diagnostic cycles. Calling these at runtime
 * while the heap is in use WILL corrupt live data and lead to
 * undefined behaviour.
 *
 * After a selftest the heap is rebuilt by _allocated = 0 followed
 * by reinitialize(). reinitialize() itself is also unsynchronised
 * and shares the same contract.
 *
 * COPY / MOVE:
 * A heap owns its memory region and its gc. Copy and move are
 * deleted to prevent accidental duplication or transfer of
 * ownership; handing a heap around happens via reference or
 * pointer.
 */
class heap final
{
    public:
        /*
         * creates a heap without memory; operator () sets it up. until then
         * malloc() returns nullptr.
         */
        heap()
            : _head_p( nullptr ),
              _size( 0 ),
              _allocated( 0 )
          #if ( mP_GARBAGE_COLLECTION != 0 )
             ,_gc_p( nullptr )
          #endif
        {
        }

        /*
         * creates a heap over the size bytes at mem_p, as heap() followed by
         * operator () ( mem_p, size, garbageCollection ). garbageCollection is a
         * byte cap for the garbage collection of this heap, not a mode; with 0
         * free() frees at once.
         */
        heap( void * const mem_p, const size_t size, const uint32_t garbageCollection = UINT32_MAX )
            : heap()
        {
            operator () ( mem_p, size, garbageCollection );
        }

        /*
         * with a garbage collection: frees the blocks still parked in it, under
         * the scheduler lock, and deletes it. the region stays the caller's;
         * blocks still allocated are not looked at.
         */
        ~heap()
        {
        #if ( mP_GARBAGE_COLLECTION != 0 )

            if( _gc_p != nullptr )
            {
                LockScheduler()
                {

                    for( void *mem_p = _gc_p->remove(); mem_p != nullptr; mem_p = _gc_p->remove() )
                    {
                        mC::heap::heapFree( mem_p, _head_p );
                    }

                }
                UnlockScheduler();

                delete _gc_p;
            }

        #endif
        }

        heap( const heap& other )              = delete;
        heap& operator = ( const heap& other ) = delete;

        /*
         * sets the heap up over the size bytes at mem_p, as one free block: the
         * start is rounded up to mC::heap::ALIGNMENT, the size down to a multiple
         * of it. call it once, on a heap without memory. with mem_p nullptr or a
         * size below mC::heap::MIN_SIZE nothing happens, without a word: the heap
         * stays without memory.
         *
         * garbageCollection is a byte cap for this heap's garbage collection, not
         * a mode - which collection exists at all, mP_GARBAGE_COLLECTION decides
         * for the whole system, see the class description:
         *   0          this heap has none: free() frees at once
         *   otherwise  free() parks the blocks; the idle task frees them, and
         *              malloc() all of them before it would fail. with
         *              mP_GARBAGE_COLLECTION n, a free() that takes the parked
         *              bytes over the cap frees its block at once; the default
         *              UINT32_MAX is no cap. the recycle variant has no cap
         * with mP_GARBAGE_COLLECTION 0 the argument is ignored. the collection
         * itself is taken through new.
         */
        void operator() ( void * const mem_p, const size_t size, const uint32_t garbageCollection = UINT32_MAX )
        {
            /*
             * do not initialize an invalid heap
             */
            if( ( mem_p == nullptr ) || ( size < mC::heap::MIN_SIZE ) )
            {
                return;
            }

        #if ( mP_GARBAGE_COLLECTION != 0 )
            if( ( garbageCollection != 0 ) && ( _gc_p == nullptr ) )
            {
                _gc_p = new mC::heap::gc( [this]
                {

                    if( void *garbage_p = _gc_p->remove(); garbage_p != nullptr )
                    {
                        _allocated -= mC::heap::bruttosize( garbage_p );
                        mC::heap::heapFree( garbage_p, _head_p );

                        return( true );
                    }

                    return( false );
                }, garbageCollection );
            }
        #else
            /*
             * mP_GARBAGE_COLLECTION == 0: no gc exists system wide, so
             * free() releases immediately. the parameter is still accepted
             * to keep the signature stable and is ignored.
             */
            (void) garbageCollection;
        #endif

            _head_p    = mC::heap::heapInitialize( mem_p, size );
            _size      = _head_p->size;
            _allocated = 0;
        }

        /*
         * empties the heap: one free block over the whole region again - but only
         * when allocated() is 0, otherwise it does nothing. the selftests end with
         * it. takes no lock: only on a heap that is set up, while no other task
         * uses it.
         */
        void reinitialize()
        {
            /*
             * CAUTION:
             * no error check or locking for speed purposes
             */
            if( _allocated == 0 )
            {
                _head_p->size   = _size;
                _head_p->next_p = nullptr;
            }

        }

        /*
         * tests the RAM of the region in three steps, each only when the one
         * before passed: the data bus (a walking one at the start of the region),
         * the address bus (at the power-of-two offsets) and every 16 bit word (a
         * pattern, then its inverse). true when all three passed. the pointers
         * that are not nullptr receive:
         *   failPattern_p  the data pattern that failed, or 0
         *   failAddr_p     the address that failed the address test; 0 when it
         *                  passed, ~0 when it did not run
         *   failMemory_p   the address that failed the memory test; 0 when it
         *                  passed, ~0 when it did not run
         * the address test reaches every address line only when the size of the
         * region is a power of two.
         *
         * DESTRUCTIVE: it overwrites the region and then empties the heap, as
         * reinitialize(). only for a heap that is set up and empty - allocated()
         * 0, so nothing is parked in its garbage collection either - while no
         * other task uses it.
         */
        bool memtest( uint16_t *failPattern_p = nullptr, uint32_t *failAddr_p = nullptr, uint32_t *failMemory_p = nullptr )
        {
            uint16_t fP;
            uint32_t fA = (uint32_t) ~0;
            uint32_t fM = (uint32_t) ~0;

            if( fP = testDataBus( (uint16_t *) _head_p ); fP == 0 )
            {

                if( fA = testAddressBus( (uint16_t *) _head_p, _size ); fA == 0 )
                {
                    fM = testMemory( (uint16_t *) _head_p, _size );
                }

            }

            bool success = ( ( fP == 0 ) &&
                             ( fA == 0 ) &&
                             ( fM == 0 ) );

            if( failPattern_p != nullptr )
            {
                *failPattern_p = fP;
            }

            if( failAddr_p != nullptr )
            {
                *failAddr_p = fA;
            }

            if( failMemory_p != nullptr )
            {
                *failMemory_p = fM;
            }

            _allocated = 0;
            reinitialize();

            return( success );
        }

        /*
         * writes 1024 random bytes to a random place of the region and reads them
         * back at once, iterations times, each block under LockSystem(). returns
         * how many blocks read back wrong: 0 passed. the random bytes are held in
         * 1024 bytes taken through ::operator new for the time of the call. the
         * region must be larger than 1024 bytes, otherwise the places lie outside
         * it. DESTRUCTIVE, with the conditions of memtest().
         */
        uint32_t randomtest( uint32_t iterations = 100 )
        {
            uint32_t *data_p  = (uint32_t *) ::operator new( 256 * sizeof( uint32_t ) );
            uint32_t  failCnt = 0;
            uint8_t  *addr_p;

            std::srand( DWT->CYCCNT );

            for( ; iterations > 0; --iterations )
            {

                for( uint32_t i = 0; i < 256; ++i )
                {
                    data_p[i] = (uint32_t) std::rand();
                }

                uint32_t addr  = (uint32_t) std::rand();
                         addr %= ( _size - 256 * sizeof( uint32_t ) );

                addr_p = (uint8_t *) _head_p + addr;

                LockSystem()
                {
                    memcpy( addr_p, data_p, 256 * sizeof( uint32_t ) );

                    if( memcmp( addr_p, data_p, 256 * sizeof( uint32_t ) ) != 0 )
                    {
                        ++failCnt;
                    }

                }
                UnlockSystem();

            }

            ::operator delete( data_p );

            _allocated = 0;
            reinitialize();

            return( failCnt );
        }

        /*
         * fills the whole region with random bytes and reads them back, iterations
         * times. returns how many bytes read back wrong, over all rounds: 0
         * passed. takes no lock. DESTRUCTIVE, with the conditions of memtest().
         */
        uint32_t allmemtest( uint32_t iterations = 1 )
        {
            uint32_t failCnt = 0;

            for( ; iterations > 0; --iterations )
            {
                uint32_t salt   = DWT->CYCCNT;
                uint8_t *data_p = (uint8_t *) _head_p;

                std::srand( salt );

                for( uint32_t i = 0; i < _size; ++i )
                {
                    data_p[i] = ( std::rand() & 0xff );
                }

                std::srand( salt );

                for( uint32_t i = 0; i < _size; ++i )
                {

                    if( data_p[i] != ( std::rand() & 0xff ) )
                    {
                        ++failCnt;
                    }

                }

            }

            _allocated = 0;
            reinitialize();

            return( failCnt );
        }

        /*
         * allocates size bytes and returns the block, aligned to
         * mC::heap::ALIGNMENT, or nullptr when there is no room or size is 0.
         * never waits. with a garbage collection, a failed attempt frees every
         * parked block and tries once more; in the recycle variant
         * (mP_GARBAGE_COLLECTION UINT32_MAX) a parked block that is large enough
         * is taken first. takes the scheduler lock.
         */
        void *malloc( const size_t size )
        {
            void *mem_p = nullptr;

            if( size != 0 )
            {
            #if ( mP_GARBAGE_COLLECTION == UINT32_MAX )

                LockScheduler()
                {

                    if( _gc_p != nullptr )
                    {

                        if( mem_p = _gc_p->remove( size ); mem_p == nullptr )       // _allocated must not be adjusted, memory is already counted as allocated when removed from the gc
                        {

                            if( mem_p = mC::heap::heapAlloc( _head_p, size ); mem_p != nullptr )
                            {
                                _allocated += mC::heap::bruttosize( mem_p );
                            }
                            else
                            {
                                /*
                                 * emergency cleanup
                                 */
                                for( void *garbage_p = _gc_p->remove(); garbage_p != nullptr; garbage_p = _gc_p->remove() )
                                {
                                    _allocated -= mC::heap::bruttosize( garbage_p );
                                    mC::heap::heapFree( garbage_p, _head_p );
                                }

                                /*
                                 * retry to allocate memory
                                 */
                                if( mem_p = mC::heap::heapAlloc( _head_p, size ); mem_p != nullptr )
                                {
                                    _allocated += mC::heap::bruttosize( mem_p );
                                }

                            }

                        }

                    }
                    else if( mem_p = mC::heap::heapAlloc( _head_p, size ); mem_p != nullptr )
                    {
                        _allocated += mC::heap::bruttosize( mem_p );
                    }

                }
                UnlockScheduler();

            #else   // ( mP_GARBAGE_COLLECTION == UINT32_MAX )

                LockScheduler()
                {

                    if( mem_p = mC::heap::heapAlloc( _head_p, size ); mem_p != nullptr )
                    {
                        _allocated += mC::heap::bruttosize( mem_p );
                    }
                #if ( mP_GARBAGE_COLLECTION != 0 )
                    else if( _gc_p != nullptr )
                    {
                        /*
                         * emergency cleanup
                         */
                        for( void *garbage_p = _gc_p->remove(); garbage_p != nullptr; garbage_p = _gc_p->remove() )
                        {
                            _allocated -= mC::heap::bruttosize( garbage_p );
                            mC::heap::heapFree( garbage_p, _head_p );
                        }

                        /*
                         * retry to allocate memory
                         */
                        if( mem_p = mC::heap::heapAlloc( _head_p, size ); mem_p != nullptr )
                        {
                            _allocated += mC::heap::bruttosize( mem_p );
                        }

                    }
                #endif  // ( mP_GARBAGE_COLLECTION != 0 )

                }
                UnlockScheduler();

            #endif  // ( mP_GARBAGE_COLLECTION == UINT32_MAX )
            }

            return( mem_p );
        }

        /*
         * gives back a block that malloc(), calloc() or realloc() of this heap
         * returned; nullptr does nothing. without a garbage collection the block
         * is free at once. with one it is parked and allocated() still counts it,
         * until the idle task or a malloc() that finds no room frees it; with
         * mP_GARBAGE_COLLECTION n, a free() that takes the parked bytes over the
         * cap frees its block at once. never for a block of objalloc(): objfree()
         * is its pair. takes the scheduler lock.
         */
        void free( void *mem_p )
        {
            /*
             * free( nullptr ) is a no-op, as in the C library this mirrors.
             * without it bruttosize() would read at mem_p - OVERHEAD
             */
            if( mem_p == nullptr )
            {
                return;
            }

            LockScheduler()
            {
            #if ( mP_GARBAGE_COLLECTION == 0 )
                _allocated -= mC::heap::bruttosize( mem_p );
                mC::heap::heapFree( mem_p, _head_p );
            #else

                if( _gc_p == nullptr )
                {
                    _allocated -= mC::heap::bruttosize( mem_p );
                    mC::heap::heapFree( mem_p, _head_p );
                }
                else
                {
                    _gc_p->add( mem_p );
                }

            #endif
            }
            UnlockScheduler();
        }

        /*
         * as free( mem_p ), but the block is free at once, past the garbage
         * collection.
         */
        void freeImmediate( void *mem_p )
        {

            if( mem_p == nullptr )
            {
                return;
            }

            LockScheduler()
            {
                _allocated -= mC::heap::bruttosize( mem_p );
                mC::heap::heapFree( mem_p, _head_p );
            }
            UnlockScheduler();
        }
        
        /*
         * moves the block into a new one of size bytes: allocates it as malloc(),
         * copies as much of the old content as fits and frees the old block as
         * free(); it never grows in place. returns the new block, or nullptr when
         * there is no room or size is 0 - then mem_p stays valid and unchanged,
         * with size 0 as well: free it yourself. mem_p nullptr: as malloc( size ).
         */
        void *realloc( void *mem_p, size_t size )
        {
            void *new_p = this->malloc( size );

            if( ( mem_p != nullptr ) && ( new_p != nullptr ) )
            {
                size = std::min( size, mC::heap::memsize( mem_p ) );

                memcpy( new_p, mem_p, size );
                this->free( mem_p );
            }

            return( new_p );
        }

        /*
         * as malloc( num * size ), with the block set to 0. num * size must not
         * overflow.
         */
        void *calloc( size_t num, size_t size )
        {
            void *new_p = this->malloc( num * size );

            if( new_p != nullptr )
            {
                memset( new_p, 0, num * size );
            }

            return( new_p );
        }

        /*
         * as objalloc<T>( 1 ): one T, default-constructed.
         */
        template<typename T>
        T *objalloc()
        {
            return( objalloc<T>( 1, (const T *) nullptr ) );
        }

        /*
         * as objalloc<T>( 1, initial ): one T, a copy of initial.
         *
         * not for integer types: there one argument is always the count, also
         * the int n of objalloc<int>( n ). one element with a value is
         * objalloc<T>( 1, value )
         */
        template<typename T, typename std::enable_if<!std::is_integral<T>::value, void>::type* = nullptr>
        T *objalloc( const T& initial )
        {
            return( objalloc( 1, &initial ) );
        }

        /*
         * as objalloc<T>( n, &initial ): n copies of initial.
         */
        template<typename T>
        T *objalloc( const size_t n, const T& initial )
        {
            return( objalloc( n, &initial ) );
        }

        /*
         * allocates n objects of T and constructs them: each a copy of *initial_p,
         * or default-constructed when initial_p is nullptr. in front of them the
         * block holds three words - the count, sizeof( T ) and the destructor - so
         * that objfree() can destroy them without knowing T; free them with
         * objfree(), never with free(). returns the first object, or nullptr when
         * n is 0 or there is no room - nothing is constructed then. T may need an
         * alignment of 4 at most (static_assert).
         *
         * objalloc<T>( n ) is this form, through the default argument. a form
         * of its own for the count alone would make every such call ambiguous
         */
        template<typename T>
        T *objalloc( const size_t n, const T *initial_p = nullptr )
        {
            /*
             * Layout of the allocated block:
             *   [ n ][ sizeof(T) ][ dtor ][ T[0] ][ T[1] ]...[ T[n-1] ]
             *
             * The three header slots are reconstructed in objfree() by
             * stepping backwards from the returned pointer. This relies on
             * two invariants:
             *   - The destructor pointer fits into the same slot as size_t.
             *   - The target platform's alignment requirement does not
             *     exceed 4 bytes (true on all supported Cortex-M cores),
             *     so the header size is naturally well-aligned for T.
             */
            static_assert( sizeof( dtor_t ) == sizeof( size_t ),
                           "objalloc/objfree assume dtor_t and size_t share the same slot size" );
            static_assert( alignof( T )     <= 4,
                           "objalloc supports types with alignment up to 4 bytes (Cortex-M limit)" );

            const size_t size  = 2 * sizeof( size_t ) + sizeof( dtor_t );
            size_t      *mem_p = nullptr;

            if( n != 0 )
            {

                if( mem_p = (size_t *) this->malloc( n * sizeof( T ) + size ); mem_p != nullptr )
                {
                    *mem_p++         = n;                                                           // store the number of objects
                    *mem_p++         = sizeof( T );                                                 // store the size of one object

                    dtor_t *dtor_p   = (dtor_t *) mem_p;                                            // store the deconstructor of the object
                           *dtor_p++ = [] (const void * p ) { static_cast<const T*>( p )->~T(); };

                    mem_p            = (size_t *) dtor_p;                                           // get the final object pointer (return value)

                    T *obj_p         = (T *) mem_p;
                       obj_p         = &obj_p[n];                                                   // get a pointer to one object for construction

                    if( initial_p == nullptr )
                    {

                        do
                        {
                            --obj_p; new( obj_p ) T();
                        }
                        while( obj_p != (T *) mem_p );

                    }
                    else
                    {

                        do
                        {
                            --obj_p; new( obj_p ) T( *initial_p );
                        }
                        while( obj_p != (T *) mem_p );

                    }

                }

            }

            return( (T *) mem_p );
        }

        /*
         * destroys the objects of a block of objalloc(), the last first, and gives
         * the block back as free(). only for a pointer that objalloc() of this
         * heap returned: not for nullptr - it reads the header in front of mem_p
         * - and never for a block of malloc().
         */
        void objfree( void *mem_p )
        {
            dtor_t  *dtor  = (dtor_t *) mem_p - 1;          // retrieve the deconstructor of the object
            size_t  *size  = (size_t *) dtor  - 1;          // retrieve the size if one object
            size_t  *n     = (size_t *) size  - 1;          // retrieve the number of objects (guaranteed > 0), n is now the final pointer to free
            uint8_t *obj_p = (uint8_t *) mem_p;             // next object to delete
                     obj_p = &obj_p[(*n) * (*size)];

            do
            {
                obj_p -= (*size); (*dtor)( obj_p );         // call destructor
            }
            while( obj_p != mem_p );

            this->free( n );                                // free the object's memory
        }

        /*
         * the size of the region the heap manages, in bytes, after its start and
         * end were rounded to mC::heap::ALIGNMENT; 0 before it is set up.
         */
        size_t size() const
        {
            return( _size );
        }

        /*
         * the largest free block, net of its header: the most one malloc() can get
         * now - not all the free memory, which on a fragmented heap is a good deal
         * more. blocks parked in the garbage collection are not counted. 0 before
         * the heap is set up. takes the scheduler lock and walks the free list.
         */
        size_t available()
        {
            size_t size;

            LockScheduler()
            {
                size = mC::heap::memAvailable( _head_p );
            }
            UnlockScheduler();

            return( size );
        }

        /*
         * the bytes in use, gross - each block with its header and rounding - and
         * with them the freed blocks still parked in the garbage collection.
         */
        size_t allocated() const
        {
            return( _allocated );
        }

    private:
        using dtor_t = void (*) ( const void * );

    private:
        mC::heap::memlnk_t *_head_p;
        size_t              _size;
        size_t              _allocated;
    #if ( mP_GARBAGE_COLLECTION != 0 )
        mC::heap::gc       *_gc_p;
    #endif

    private:
        using datum = uint16_t;

        datum testDataBus( volatile datum *address_p )
        {
            datum pattern;
            bool  success;

            /*
             * Perform a walking 1's test at the given address.
             */
            for( pattern = 1; pattern != 0; pattern <<= 1 )
            {
                /*
                 * Write the test pattern.
                 */
                LockSystem()
                {
                    *address_p = pattern;
                    success    = ( *address_p == pattern );
                }
                UnlockSystem();

                /*
                 * Read it back (immediately is okay for this test).
                 */
                if( !success )
                {
                    return( pattern );
                }

            }

            return( 0 ) ;
        }

        uint32_t testAddressBus( volatile datum base[], uint32_t n )
        {
            uint32_t mask = ( n / sizeof( datum ) - 1 );
            uint32_t offset;
            uint32_t testOffset;

            datum pattern     = (datum) 0xAAAAAAAA;
            datum antipattern = (datum) 0x55555555;


            /*
             * Write the default pattern at each of the power-of-two offsets.
             */
            for( offset = 1; ( offset & mask ) != 0; offset <<= 1 )
            {
                base[offset] = pattern;
            }

            /*
             * Check for address bits stuck high.
             */
            testOffset       = 0;
            base[testOffset] = antipattern;

            for( offset = 1; ( offset & mask ) != 0; offset <<= 1 )
            {

                if( base[offset] != pattern )
                {
                    return( (uint32_t) &base[offset]);
                }

            }

            base[testOffset] = pattern;

            /*
             * Check for address bits stuck low or shorted.
             */
            for( testOffset = 1; ( testOffset & mask) != 0; testOffset <<= 1 )
            {
                base[testOffset] = antipattern;

                if( base[0] != pattern )
                {
                    return( (uint32_t) &base[testOffset] );
                }

                for( offset = 1; ( offset & mask ) != 0; offset <<= 1 )
                {

                    if( ( base[offset] != pattern ) && ( offset != testOffset ) )
                    {
                        return( (uint32_t) &base[testOffset] );
                    }

                }

                base[testOffset] = pattern;
            }

            return( 0 );
        }

        uint32_t testMemory( volatile datum base[], uint32_t n )
        {
            uint32_t nWords = n / sizeof( datum );
            uint32_t offset;

            datum pattern;
            datum antipattern;

            /*
             * Fill memory with a known pattern.
             */
            for( pattern = 1, offset = 0; offset < nWords; ++pattern, ++offset )
            {
                base[offset] = pattern;
            }

            /*
             * Check each location and invert it for the second pass.
             */
            for( pattern = 1, offset = 0; offset < nWords; ++pattern, ++offset )
            {

                if( base[offset] != pattern )
                {
                    return( (uint32_t) &base[offset] );
                }

                antipattern  = ~pattern;
                base[offset] = antipattern;
            }

            /*
             * Check each location for the inverted pattern and zero it.
             */
            for( pattern = 1, offset = 0; offset < nWords; ++pattern, ++offset )
            {
                antipattern = ~pattern;

                if( base[offset] != antipattern )
                {
                    return( (uint32_t) &base[offset] );
                }

            }

            return( 0 );
        }

};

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

