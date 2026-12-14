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
 * microPlasma add-on: mA::set
 *
 ******************************************************************************/
#ifndef __mA_set_HPP__
#define __mA_set_HPP__

/**
 * include files
 *******************************************************************************
 */
#include "microPlasma.hpp"
#include "mA_allocator.hpp"
#include "mA_list.hpp"
#include "mA_serializer.hpp"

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
#ifndef mA_SETORDER
#define mA_SETORDER
/*
 * setorder - what a lookup that hits does to the entry it finds, in mA::set,
 * mA::map and mA::multimap. every lookup scans from the head.
 *   NONE  nothing: the entry stays where it is
 *   HEAD  it moves to the head, where the next lookup of the key finds it at
 *         the first comparison
 *   TAIL  it moves to the tail, where a scan finds it last. the head then
 *         holds the entry used least recently, the one a cache evicts:
 *         RemoveFirst() of a map takes it in O(1)
 * a new key goes to the head with NONE and HEAD, to the tail with TAIL.
 */
enum class setorder
{
    NONE,
    HEAD,
    TAIL
};
#endif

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
 * set - keys, each at most once, kept in a list
 *
 * a lookup scans the entries from the head and compares the keys with ==, so
 * TKey needs operator == and nothing else. every lookup is O(n) in the worst
 * case; ORDER decides what a lookup that hits does (see setorder). A is the
 * allocator policy of the entries; A = void takes the global operator
 * new/delete, which the kernel routes to its heap.
 *
 * the keys live in an mA::sta::dll::list, and every call that reads or
 * changes them takes its lock once - see Lock() - except Count() and
 * IsEmpty(), which read without it. an iterator is a pointer to an entry:
 * it->key. keys are default constructed, assigned and serialised with the
 * set: no pointers.
 *
 * NOTE
 * Remove() with an iterator is a template that takes only an iterator. so a
 * number - 0 too, which would also be a null pointer constant - is a key: on a
 * set<uint32_t>, Remove( 0 ) removes the key 0
 */
template<typename TKey, setorder ORDER = setorder::NONE, class A = void>
class set: public ISerializable, public allocator<A>
{
    protected:
        struct entry_t: public ISerializable
        {
            TKey key;

            /*
             * ISerializable is inherited to satisfy the serializer's
             * is_base_of<ISerializable, T> dispatch (see mA_serializer).
             * Without this inheritance the dispatcher would take the
             * memcpy-as-standard-layout path, which is unsafe for a
             * type that owns sub-resources through its members.
             *
             * These overrides are intentionally no-ops: the enclosing
             * set serializes its entries through its own serialize()
             * and never invokes entry_t's versions directly.
             */
            virtual void serialize( ISerializer& /* s */ ) const override
            {   // not to be used
            }

            virtual void deserialize( ISerializer& /* s */ ) override
            {   // not to be used
            }

        };

    public:
        using iterator = entry_t*;

    public:
        /*
         * creates an empty set.
         */
        set()
        {
        }

        virtual ~set()
        {
        }

        /*
         * copies the keys of other, in its order, under the lock of other. a key
         * whose memory cannot be had is left out.
         */
        set( const set& other )
            : _items( other._items )
        {
        }

        /*
         * takes over the keys of other, which is empty then. no lock is taken.
         */
        set( set&& other )
            : _items( std::move( other._items ) )
        {
        }

        /*
         * replaces the keys with copies of those of other, in its order, in the
         * two steps of mA::dll::list::CopyList(): the copies are made under the
         * lock of other and replace the keys under the lock of this set, never
         * both at once. a set assigned to itself stays as it is. a key whose
         * memory cannot be had is left out.
         */
        const set& operator = ( const set& other )
        {
            _items = other._items;
            return( *this );
        }

        /*
         * swaps the keys with those of other, as the move assignment of
         * mA::dll::list does, but without a lock: other holds the old keys then.
         */
        const set& operator = ( set&& other )
        {
            _items = std::move( other._items );
            return( *this );
        }

        /*
         * true when key is in the set. a hit moves as ORDER says, unless
         * keepOrder is true.
         *
         * Note on the keepOrder default:
         *
         * With ORDER != setorder::NONE, Contains() promotes the matched
         * entry to the head or tail by default. This is intentional: the
         * typical pattern is
         *     if( set.Contains(key) ) { ... }
         * and with setorder::HEAD promoting the entry during Contains()
         * makes subsequent lookups of the key faster. With setorder::TAIL
         * the entry goes to the tail, where the next scan from the head
         * finds it last. Pass keepOrder = true if the order must not
         * change.
         */
        bool Contains( const TKey& key, bool keepOrder = false ) const
        {
            bool found;

            _items.Lock();
            {
                found = ( find( key, keepOrder ) != nullptr );
            }
            _items.Unlock();

            return( found );
        }

        /*
         * adds key when it is missing - at the tail with TAIL, at the head
         * otherwise; a key that is there moves as ORDER says unless keepOrder is
         * true. the memory for a new key must be there.
         */
        template<typename QKey, typename std::enable_if<std::is_convertible<QKey, TKey>::value, void>::type* = nullptr>
        void Add( QKey&& key, bool keepOrder = false )
        {
            _items.Lock();
            {

                if( entry_t *entry_p = find( key, keepOrder ); entry_p == nullptr )
                {

                    if constexpr ( ORDER == setorder::TAIL )
                    {
                        entry_p = _items.AddTail();
                    }
                    else
                    {
                        entry_p = _items.AddHead();
                    }

                    entry_p->key = std::forward<QKey>( key );
                }

            }
            _items.Unlock();
        }

        /*
         * removes key when it is there.
         */
        void Remove( const TKey& key )
        {
            _items.Lock();
            {

                if( entry_t *entry_p = find( key, true ); entry_p != nullptr )
                {
                    _items.Remove( entry_p );
                }

            }
            _items.Unlock();
        }

        /*
         * as Remove( it->key ): a search for the key, not an unlink of the entry.
         * it is read before the lock is taken and must point to an entry of this
         * set.
         */
        template<typename P, typename std::enable_if<std::is_convertible<P *, entry_t *>::value, void>::type* = nullptr>
        void Remove( P *it )
        {
            Remove( it->key );
        }

        /*
         * the entry at the head, nullptr when the set is empty. an iterator stays
         * valid until its entry is removed; to walk while other tasks use the set,
         * hold Lock() - with HEAD or TAIL a lookup moves entries.
         */
        iterator GetFirst() const
        {
            iterator it;

            _items.Lock();
            {
                it = _items.GetHead();
            }
            _items.Unlock();

            return( it );
        }

        /*
         * the entry after it; nullptr at the tail, or when it is not an entry of
         * this set.
         */
        iterator GetNext( iterator it ) const
        {
            _items.Lock();
            {
                it = _items.GetNext( it );
            }
            _items.Unlock();

            return( it );
        }

        /*
         * the entry before it; nullptr at the head, or when it is not an entry of
         * this set.
         */
        iterator GetPrev( iterator it ) const
        {
            _items.Lock();
            {
                it = _items.GetPrev( it );
            }
            _items.Unlock();

            return( it );
        }

        /*
         * the entry at the tail, nullptr when the set is empty.
         */
        iterator GetLast() const
        {
            iterator it;

            _items.Lock();
            {
                it = _items.GetTail();
            }
            _items.Unlock();

            return( it );
        }

        /*
         * true when the set holds no key; read without the lock.
         */
        bool IsEmpty() const
        {
            return( _items.IsEmpty() );
        }

        /*
         * how many keys the set holds; read without the lock.
         */
        size_t Count() const
        {
            return( _items.Count() );
        }

        /*
         * removes every key.
         */
        void Purge()
        {
            _items.Lock();
            {
                _items.Purge();
            }
            _items.Unlock();
        }

        /*
         * waits until the set holds a key, as mA::dll::list::Wait(): true then,
         * false after timeout ticks, Abort() or an abort of the waiting task.
         */
        bool Wait( uint32_t timeout = mT::timeout::INFINITE ) const
        {
            return( _items.Wait( timeout ) );
        }

        /*
         * resumes every task waiting in Wait(): their Wait() returns false. the
         * keys stay.
         */
        void Abort() const
        {
            _items.Abort();
        }

        /*
         * takes the lock of the set, the one every call takes, to bracket several
         * calls; it is the lock of its list, see mA::dll::list::Lock().
         */
        void Lock() const
        {
            _items.Lock();
        }

        /*
         * gives back one Lock() of the calling task.
         */
        void Unlock() const
        {
            _items.Unlock();
        }

    protected:
        mutable mA::sta::dll::list<entry_t, A> _items;

    protected:
        /*
         * the entry of key, searched from the head; nullptr when it is missing. a
         * hit moves as ORDER says unless keepOrder is true. takes no lock.
         */
        entry_t *find( const TKey& key, bool keepOrder = false ) const
        {
            entry_t *entry_p;

            for( entry_p = _items.GetHead(); entry_p != nullptr; entry_p = _items.GetNext( entry_p ) )
            {

                if( entry_p->key == key )
                {

                    if( !keepOrder )
                    {

                        if constexpr ( ORDER == setorder::HEAD )
                        {
                            _items.MoveHead( entry_p );
                        }
                        else if constexpr ( ORDER == setorder::TAIL )
                        {
                            _items.MoveTail( entry_p );
                        }

                    }

                    break;
                }

            }

            return( entry_p );
        }

        /*
         * appends key at the tail, without a search and without a lock; the
         * memory for it must be there.
         */
        template<typename QKey>
        void push_back( QKey&& key )
        {
            entry_t *entry_p = _items.AddTail();
            entry_p->key     = std::forward<QKey>( key );
        }

    public:
        /*
         * writes the number of keys and then every key, head first, under the
         * lock.
         */
        virtual void serialize( ISerializer& s ) const override
        {
            _items.Lock();
            {
                s << (uint32_t) Count();

                for( iterator it = GetFirst(); it != nullptr; it = GetNext( it ) )
                {
                    s << it->key;
                }

            }
            _items.Unlock();
        }

        /*
         * replaces the keys with those in s, in the order written, under the
         * lock: reads the number of keys - when it does not come whole the set
         * stays as it was - and then the keys. a key the stream no longer holds
         * comes out as TKey(); the memory for every key must be there.
         */
        virtual void deserialize( ISerializer& s ) override
        {
            _items.Lock();
            {
                uint32_t count;

                /*
                 * a count that did not come whole leaves the set as it was
                 */
                if( s.ReadRaw( &count, sizeof( count ) ) == sizeof( count ) )
                {
                    /*
                     * deserialize RESTORES, it does not append - without this a
                     * second load would leave duplicate keys shadowing each other
                     */
                    Purge();

                    for( uint32_t i = 0; i < count; ++i )
                    {
                        TKey t = TKey();

                        s >> t;
                        push_back( std::move( t ) );
                    }

                }

            }
            _items.Unlock();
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

