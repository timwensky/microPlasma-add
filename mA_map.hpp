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
 * microPlasma add-on: mA::map
 *
 ******************************************************************************/
#ifndef __mA_map_HPP__
#define __mA_map_HPP__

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
 * valuetarget - what a map assigns a value of type T to when it hands it out into
 * a Q: the T in it when Q is T, is derived from T or converts to T&, otherwise the
 * Q itself, when both are classes. a number goes to its own type only, so none is
 * cut off.
 */
template<class Q, class T, bool DIRECT = std::is_convertible<Q&, T&>::value>
using valuetarget = typename std::enable_if<DIRECT || ( std::is_class<Q>::value && std::is_class<T>::value ),
                                            typename std::conditional<DIRECT, T, Q>::type>::type;

/*
 * map - one value per key, kept in a list
 *
 * a lookup scans the entries from the head and compares the keys with ==, so
 * TKey needs operator == and nothing else. every lookup is O(n) in the worst
 * case; ORDER decides what a lookup that hits does (see setorder). A is the
 * allocator policy of the entries; A = void takes the global operator
 * new/delete, which the kernel routes to its heap.
 *
 * the entries live in an mA::sta::dll::list, and every call that reads or
 * changes them takes its lock once - see Lock() - except Count() and
 * IsEmpty(), which read without it. an iterator is a pointer to an entry:
 * it->key, it->value. keys and values are default constructed, assigned and
 * serialised with the map: no pointers.
 *
 * a call that hands out a value, from Get() to GetLast(), takes a TValue or an
 * object of another class that a TValue can be assigned to, such as the same
 * class with another allocator policy.
 */
template<typename TKey, class TValue, setorder ORDER = setorder::NONE, class A = void>
class map: public ISerializable, public allocator<A>
{
    protected:
        struct entry_t: public ISerializable
        {
            TKey   key;
            TValue value;

            /*
             * ISerializable is inherited to satisfy the serializer's
             * is_base_of<ISerializable, T> dispatch (see mA_serializer).
             * Without this inheritance the dispatcher would take the
             * memcpy-as-standard-layout path, which is unsafe for a
             * type that owns sub-resources through its members.
             *
             * These overrides are intentionally no-ops: the enclosing
             * map serializes its entries through its own serialize()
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
         * creates an empty map.
         */
        map()
        {
        }

        virtual ~map()
        {
        }

        /*
         * copies the entries of other, in its order, under the lock of other. an
         * entry whose memory cannot be had is left out.
         */
        map( const map& other )
            : _items( other._items )
        {
        }

        /*
         * takes over the entries of other, which is empty then. no lock is taken.
         */
        map( map&& other )
            : _items( std::move( other._items ) )
        {
        }

        /*
         * replaces the entries with copies of those of other, in its order, in the
         * two steps of mA::dll::list::CopyList(): the copies are made under the
         * lock of other and replace the entries under the lock of this map, never
         * both at once. a map assigned to itself stays as it is. an entry whose
         * memory cannot be had is left out.
         */
        const map& operator = ( const map& other )
        {
            _items = other._items;
            return( *this );
        }

        /*
         * swaps the entries with those of other, as the move assignment of
         * mA::dll::list does, but without a lock: other holds the old entries
         * then.
         */
        const map& operator = ( map&& other )
        {
            _items = std::move( other._items );
            return( *this );
        }

        /*
         * copies the value of key into value. true when the key is there; false,
         * value unchanged, when not. with HEAD or TAIL the entry found always
         * moves: Get() is const, but it reorders the map.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool Get( const TKey& key, QValue& value ) const
        {
            QTarget& target = value;
            entry_t *entry_p;

            _items.Lock();
            {

                if( entry_p = find( key ); entry_p != nullptr )
                {
                    target = entry_p->value;
                }

            }
            _items.Unlock();

            return( entry_p != nullptr );
        }

        /*
         * sets the value of key: an entry that is there gets value, a missing key
         * is added with it - at the tail with TAIL, at the head otherwise. a hit
         * moves as ORDER says unless keepOrder is true. true when key holds value
         * now; false when the memory for a new entry cannot be had - the map is
         * unchanged then.
         */
        template<typename QKey, typename QValue, typename std::enable_if<std::is_convertible<QKey, TKey>::value && std::is_convertible<QValue, TValue>::value, void>::type* = nullptr>
        bool Set( QKey&& key, QValue&& value, bool keepOrder = false )
        {
            entry_t *entry_p;

            _items.Lock();
            {

                if( entry_p = find( key, keepOrder ); entry_p == nullptr )
                {

                    if constexpr ( ORDER == setorder::TAIL )
                    {
                        entry_p  = _items.AddTail();
                    }
                    else
                    {
                        entry_p  = _items.AddHead();
                    }

                    if( entry_p != nullptr )
                    {
                        entry_p->key   = std::forward<QKey>( key );
                        entry_p->value = std::forward<QValue>( value );
                    }

                }
                else
                {
                    entry_p->value = std::forward<QValue>( value );
                }

            }
            _items.Unlock();

            return( entry_p != nullptr );
        }


        /*
         * true when key is in the map. a hit moves as ORDER says, unless
         * keepOrder is true.
         *
         * Note on the keepOrder default:
         *
         * With ORDER != setorder::NONE, Contains() promotes the matched
         * entry to the head or tail by default. This is intentional: the
         * typical pattern is
         *     if( map.Contains(key) ) { map.Get(key, v); ... }
         * and with setorder::HEAD promoting the entry during Contains()
         * makes the subsequent Get() a head hit, turning a pair of O(n)
         * scans into one. With setorder::TAIL the entry goes to the tail,
         * where the next scan from the head finds it last: TAIL serves
         * eviction through RemoveFirst(), not repeated lookups.
         * Pass keepOrder = true if the order must not change.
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
         * removes key and its value. true when the key was there, false when not.
         */
        bool Remove( const TKey& key )
        {
            bool success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = find( key, true ); entry_p != nullptr )
                {
                    success = true;

                    _items.Remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * as Remove( key ), and moves the value into value first; value is
         * unchanged when the key is not there.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool Remove( const TKey& key, QValue& value )
        {
            QTarget& target  = value;
            bool     success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = find( key, true ); entry_p != nullptr )
                {
                    target  = std::move( entry_p->value );
                    success = true;

                    _items.Remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * takes the entry at the head, without a search - O(1): moves its value
         * into value and removes it. false, value unchanged, when the map is
         * empty. the head holds the key added last with NONE, the one used last
         * with HEAD and the one used least recently with TAIL.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool RemoveFirst( QValue& value )
        {
            QTarget& target  = value;
            bool     success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = _items.GetHead(); entry_p != nullptr )
                {
                    target  = std::move( entry_p->value );
                    success = true;

                    _items.Remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * as RemoveFirst( value ), and moves the key into key as well.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool RemoveFirst( TKey& key, QValue& value )
        {
            QTarget& target  = value;
            bool     success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = _items.GetHead(); entry_p != nullptr )
                {
                    key     = std::move( entry_p->key );
                    target  = std::move( entry_p->value );
                    success = true;

                    _items.Remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * removes every entry whose value predicate accepts. predicate gets a
         * pointer to each value, from the head, under the lock, and must not
         * change the map; the matches are gathered in a std::vector first.
         */
        void Remove( const std::function<bool (TValue *)>& predicate )
        {
            _items.Lock();
            {
                std::vector<entry_t *> removables;
                removables.reserve( _items.Count() );

                for( entry_t *entry_p = _items.GetHead(); entry_p != nullptr; entry_p = _items.GetNext( entry_p ) )
                {

                    if( predicate( &entry_p->value ) )
                    {
                        removables.push_back( entry_p );
                    }

                }

                for( entry_t *entry_p: removables )
                {
                    _items.Remove( entry_p );
                }

            }
            _items.Unlock();
        }

        /*
         * the entry at the head, nullptr when the map is empty. an iterator stays
         * valid until its entry is removed; to walk while other tasks use the map,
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
         * this map.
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
         * this map.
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
         * the entry at the tail, nullptr when the map is empty.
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
         * as GetFirst(), and copies key and value of that entry; both stay
         * unchanged when it returns nullptr.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetFirst( TKey& key, QValue& value ) const
        {
            QTarget& target = value;
            iterator it;

            _items.Lock();
            {

                if( it = _items.GetHead(); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * as GetNext( it ), and copies key and value as GetFirst( key, value ).
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetNext( iterator it, TKey& key, QValue& value ) const
        {
            QTarget& target = value;

            _items.Lock();
            {

                if( it = _items.GetNext( it ); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * as GetPrev( it ), and copies key and value as GetFirst( key, value ).
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetPrev( iterator it, TKey& key, QValue& value ) const
        {
            QTarget& target = value;

            _items.Lock();
            {

                if( it = _items.GetPrev( it ); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * as GetLast(), and copies key and value as GetFirst( key, value ).
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetLast( TKey& key, QValue& value ) const
        {
            QTarget& target = value;
            iterator it;

            _items.Lock();
            {

                if( it = _items.GetTail(); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * true when the map holds no entry; read without the lock.
         */
        bool IsEmpty() const
        {
            return( _items.IsEmpty() );
        }

        /*
         * how many entries the map holds; read without the lock.
         */
        size_t Count() const
        {
            return( _items.Count() );
        }

        /*
         * removes every entry.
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
         * waits until the map holds an entry, as mA::dll::list::Wait(): true then,
         * false after timeout ticks, Abort() or an abort of the waiting task.
         */
        bool Wait( uint32_t timeout = mT::timeout::INFINITE ) const
        {
            return( _items.Wait( timeout ) );
        }

        /*
         * resumes every task waiting in Wait(): their Wait() returns false. the
         * entries stay.
         */
        void Abort() const
        {
            _items.Abort();
        }

        /*
         * takes the lock of the map, the one every call takes, to bracket several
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

        /*
         * the value of key, by reference. a missing key is added, its value
         * value-initialised - at the tail with TAIL, at the head otherwise; a hit
         * always moves as ORDER says. the reference points into the entry and
         * stays valid until the entry is removed, but it is used after the lock
         * is released (see the NOTE below). the memory for a new entry must be
         * there.
         */
        TValue& operator [] ( const TKey& key )
        {
            entry_t *entry_p;

            _items.Lock();
            {

                if( entry_p = find( key ); entry_p == nullptr )
                {

                    if constexpr ( ORDER == setorder::TAIL )
                    {
                        entry_p  = _items.AddTail();
                    }
                    else
                    {
                        entry_p  = _items.AddHead();
                    }

                    entry_p->key   = key;
                    entry_p->value = TValue();  // value-initialize: a trivially default-constructible
                }                               // TValue would otherwise be indeterminate here

            }
            _items.Unlock();

            /*
             * NOTE
             * the reference points into the node and is handed out after the
             * lock is released - that is inherent to operator[], which must
             * return TValue& for m[key] = v to work at all. use Get()/Set()
             * where the copy has to be taken under the lock
             */
            return( entry_p->value );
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
         * appends key with value at the tail, without a search and without a
         * lock; the memory for it must be there.
         */
        template<typename QKey, typename QValue>
        void push_back( QKey&& key, QValue&& value )
        {
            entry_t *entry_p = _items.AddTail();
            entry_p->key     = std::forward<QKey>( key );
            entry_p->value   = std::forward<QValue>( value );
        }

    public:
        /*
         * writes the number of entries and then key and value of each, head
         * first, under the lock.
         */
        virtual void serialize( ISerializer& s ) const override
        {
            _items.Lock();
            {
                s << (uint32_t) Count();

                for( iterator it = GetFirst(); it != nullptr; it = GetNext( it ) )
                {
                    s << it->key;
                    s << it->value;
                }

            }
            _items.Unlock();
        }

        /*
         * replaces the entries with those in s, in the order written, under the
         * lock: reads the number of entries - when it does not come whole the map
         * stays as it was - and then key and value of each. what the stream no
         * longer holds comes out as TKey() and TValue(); the memory for every
         * entry must be there.
         */
        virtual void deserialize( ISerializer& s ) override
        {
            _items.Lock();
            {
                uint32_t count;

                /*
                 * a count that did not come whole leaves the map as it was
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
                        TKey   key   = TKey();
                        TValue value = TValue();

                        s >> key;
                        s >> value;

                        push_back( std::move( key ), std::move( value ) );
                    }

                }

            }
            _items.Unlock();
        }

};

/*
 * multimap
 * allows multiple entries per key
 *
 * as map, but a key holds a primary value and a chain of further values
 * behind it, each of them an allocation of its own from A. Get(), Set() and
 * operator [] address the primary value only, Add() puts a further value
 * under a key. Remove( key ) and Remove( key, value ) take one value - the
 * next one steps up -, RemoveAll() takes the key with all its values.
 * Count() counts keys, CountValues() values. an iterator gives a key and its
 * primary value.
 */
template<typename TKey, class TValue, setorder ORDER = setorder::NONE, class A = void>
class multimap: public ISerializable, public allocator<A>
{
    protected:
        struct subentry_t: public ::sll::node<subentry_t>, public ISerializable
        {
            TValue value;

            /*
             * See comment on map::entry_t regarding the ISerializable
             * inheritance and the intentionally empty overrides.
             */
            virtual void serialize( ISerializer& /* s */ ) const override
            {   // not to be used
            }

            virtual void deserialize( ISerializer& /* s */ ) override
            {   // not to be used
            }

        };

        struct entry_t: public ISerializable
        {
            TKey   key;
            TValue value;

            ::sll::list<subentry_t> children;

            /*
             * See comment on map::entry_t regarding the ISerializable
             * inheritance and the intentionally empty overrides.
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
         * creates an empty multimap.
         */
        multimap()
        {
        }

        /*
         * NOTE
         * the subentries are allocated one by one in add() and are only
         * released by remove() / removeAll(), and with the old content by
         * operator =. entry_t::children is an intrusive sll::list, which
         * owns nothing and has no destructor, so destroying _items would
         * drop the entries and leak every subentry hanging on them. Purge()
         * does exactly the right thing.
         */
        virtual ~multimap()
        {
            Purge();
        }

        /*
         * copies every key of other with all its values, in its order, under the
         * lock of other. when memory runs out the copy is incomplete: a key that
         * cannot be added ends it, a value that cannot be added ends its chain.
         */
        multimap( const multimap& other )
        {
            copyFrom( other, _items );
        }

        /*
         * takes over the keys and values of other, which is empty then. no lock is
         * taken.
         */
        multimap( multimap&& other )
            : _items( std::move( other._items ) )
        {
        }

        /*
         * replaces the content with a copy of other, as the copy constructor
         * makes it, in two steps as mA::dll::list::CopyList(): the copy is made
         * in a list of its own under the lock of other and replaces the content
         * under the lock of this multimap, never both at once; the old keys and
         * values go after that, outside both locks. a multimap assigned to itself
         * stays as it is.
         */
        const multimap& operator = ( const multimap& other )
        {

            if( this != &other )
            {
                mA::sta::dll::list<entry_t, A> copy;

                copyFrom( other, copy );

                _items.Lock();
                {
                    _items = std::move( copy );     // copy holds the old entries then
                }
                _items.Unlock();

                for( entry_t *entry_p = copy.GetHead(); entry_p != nullptr; entry_p = copy.GetNext( entry_p ) )
                {

                    for( subentry_t *sub_p = entry_p->children.RemoveHead(); sub_p != nullptr; sub_p = entry_p->children.RemoveHead() )
                    {
                        sub_p->~subentry_t();
                        this->_d( sub_p );
                    }

                }

            }

            return( *this );
        }

        /*
         * swaps the content with that of other, as the move assignment of
         * mA::dll::list does, but without a lock: other holds the old keys and
         * values then.
         */
        const multimap& operator = ( multimap&& other )
        {
            _items = std::move( other._items );
            return( *this );
        }

        /*
         * copies the primary value of key into value. true when the key is there;
         * false, value unchanged, when not. with HEAD or TAIL the entry found
         * always moves: Get() is const, but it reorders the multimap.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool Get( const TKey& key, QValue& value ) const
        {
            QTarget& target = value;
            entry_t *entry_p;

            _items.Lock();
            {

                if( entry_p = find( key ); entry_p != nullptr )
                {
                    target = entry_p->value;
                }

            }
            _items.Unlock();

            return( entry_p != nullptr );
        }

        /*
         * sets the primary value of key, the further values stay; a missing key is
         * added with value - at the tail with TAIL, at the head otherwise. a hit
         * moves as ORDER says unless keepOrder is true. true when key holds value
         * now; false when the memory for a new entry cannot be had - nothing
         * changed then.
         */
        template<typename QKey, typename QValue, typename std::enable_if<std::is_convertible<QKey, TKey>::value && std::is_convertible<QValue, TValue>::value, void>::type* = nullptr>
        bool Set( QKey&& key, QValue&& value, bool keepOrder = false )
        {
            entry_t *entry_p;

            _items.Lock();
            {

                if( entry_p = find( key, keepOrder ); entry_p == nullptr )
                {
                    entry_p = push( std::forward<QKey>( key ), std::forward<QValue>( value ), ORDER == setorder::TAIL );
                }
                else
                {
                    entry_p->value = std::forward<QValue>( value );
                }

            }
            _items.Unlock();

            return( entry_p != nullptr );
        }

        /*
         * adds value under key. a missing key is added with it as its primary
         * value - at the tail with TAIL, at the head otherwise. a key that is
         * there keeps its place - this lookup moves nothing - and value goes to
         * the end of its chain; with childToFront true it goes in front of all
         * and becomes the primary value, the old one the first further value.
         * true when value is in; false when its memory cannot be had - nothing
         * changed then.
         */
        template<typename QKey, typename QValue, typename std::enable_if<std::is_convertible<QKey, TKey>::value && std::is_convertible<QValue, TValue>::value, void>::type* = nullptr>
        bool Add( QKey&& key, QValue&& value, bool childToFront = false )
        {
            entry_t *entry_p;

            _items.Lock();
            {

                if( entry_p = find( key, true ); entry_p == nullptr )
                {
                    entry_p = push( std::forward<QKey>( key ), std::forward<QValue>( value ), ORDER == setorder::TAIL );
                }
                else if( add( entry_p, std::forward<QValue>( value ), !childToFront ) == nullptr )
                {
                    entry_p = nullptr;
                }

            }
            _items.Unlock();

            return( entry_p != nullptr );
        }

        /*
         * true when key is in the multimap. a hit moves as ORDER says, unless
         * keepOrder is true.
         *
         * Note on the keepOrder default:
         *
         * With ORDER != setorder::NONE, Contains() promotes the matched
         * entry to the head or tail by default. This is intentional: the
         * typical pattern is
         *     if( map.Contains(key) ) { map.Get(key, v); ... }
         * and with setorder::HEAD promoting the entry during Contains()
         * makes the subsequent Get() a head hit, turning a pair of O(n)
         * scans into one. With setorder::TAIL the entry goes to the tail,
         * where the next scan from the head finds it last: TAIL serves
         * eviction through RemoveFirst(), not repeated lookups.
         * Pass keepOrder = true if the order must not change.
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
         * removes one value of key, the primary one: the first further value
         * steps up, and with the last value the key goes. true when the key was
         * there.
         */
        bool Remove( const TKey& key )
        {
            bool success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = find( key, true ); entry_p != nullptr )
                {
                    success = true;
                    remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * removes key with all its values; returns how many values that were, 0
         * when the key was not there.
         */
        size_t RemoveAll( const TKey& key )
        {
            uint32_t removed = 0;

            _items.Lock();
            {

                if( entry_t *entry_p = find( key ); entry_p != nullptr )
                {
                    removed = removeAll( entry_p );
                }

            }
            _items.Unlock();

            return( removed );
        }

        /*
         * as Remove( key ), and moves the value it takes into value first; value
         * is unchanged when the key is not there.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool Remove( const TKey& key, QValue& value )
        {
            QTarget& target  = value;
            bool     success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = find( key, true ); entry_p != nullptr )
                {
                    target  = std::move( entry_p->value );
                    success = true;

                    remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * takes one value of the key at the head, without a search - O(1): moves
         * its primary value into value; the next value steps up, and with the
         * last one the key goes. false, value unchanged, when the multimap is
         * empty.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool RemoveFirst( QValue& value )
        {
            QTarget& target  = value;
            bool     success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = _items.GetHead(); entry_p != nullptr )
                {
                    target  = std::move( entry_p->value );
                    success = true;

                    remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * as RemoveFirst( value ), and gives the key into key: moved when the key
         * goes with its last value, copied when a further value keeps the entry -
         * it keeps its key then.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        bool RemoveFirst( TKey& key, QValue& value )
        {
            QTarget& target  = value;
            bool     success = false;

            _items.Lock();
            {

                if( entry_t *entry_p = _items.GetHead(); entry_p != nullptr )
                {

                    if( entry_p->children.IsEmpty() )
                    {
                        key = std::move( entry_p->key );
                    }
                    else
                    {
                        key = entry_p->key;
                    }

                    target  = std::move( entry_p->value );
                    success = true;

                    remove( entry_p );
                }

            }
            _items.Unlock();

            return( success );
        }

        /*
         * removes whole KEYS, not single values: the predicate is shown each
         * key's primary value and a match takes the key with its entire chain.
         * hence RemoveAll and not Remove - in this class Remove() operates on
         * values and RemoveAll() on keys. predicate runs from the head under
         * the lock and must not change the multimap; the matches are gathered
         * in a std::vector first
         */
        void RemoveAll( const std::function<bool (TValue *)>& predicate )
        {
            _items.Lock();
            {
                std::vector<entry_t *> removables;
                removables.reserve( _items.Count() );

                for( entry_t *entry_p = _items.GetHead(); entry_p != nullptr; entry_p = _items.GetNext( entry_p ) )
                {

                    if( predicate( &entry_p->value ) )
                    {
                        removables.push_back( entry_p );
                    }

                }

                for( entry_t *entry_p: removables )
                {
                    removeAll( entry_p );
                }

            }
            _items.Unlock();
        }

        /*
         * the entry of the key at the head, nullptr when the multimap is empty:
         * it->key, it->value the primary value. an iterator stays valid until its
         * key is removed; to walk while other tasks use the multimap, hold Lock()
         * - with HEAD or TAIL a lookup moves entries.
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
         * this multimap.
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
         * this multimap.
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
         * the entry at the tail, nullptr when the multimap is empty.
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
         * as GetFirst(), and copies the key and the primary value of that entry;
         * both stay unchanged when it returns nullptr.
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetFirst( TKey& key, QValue& value ) const
        {
            QTarget& target = value;
            iterator it;

            _items.Lock();
            {

                if( it = _items.GetHead(); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * as GetNext( it ), and copies key and primary value as
         * GetFirst( key, value ).
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetNext( iterator it, TKey& key, QValue& value ) const
        {
            QTarget& target = value;

            _items.Lock();
            {

                if( it = _items.GetNext( it ); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * as GetPrev( it ), and copies key and primary value as
         * GetFirst( key, value ).
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetPrev( iterator it, TKey& key, QValue& value ) const
        {
            QTarget& target = value;

            _items.Lock();
            {

                if( it = _items.GetPrev( it ); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * as GetLast(), and copies key and primary value as
         * GetFirst( key, value ).
         */
        template<class QValue, class QTarget = valuetarget<QValue, TValue>>
        iterator GetLast( TKey& key, QValue& value ) const
        {
            QTarget& target = value;
            iterator it;

            _items.Lock();
            {

                if( it = _items.GetTail(); it != nullptr )
                {
                    key    = it->key;
                    target = it->value;
                }

            }
            _items.Unlock();

            return( it );
        }

        /*
         * true when the multimap holds no key; read without the lock.
         */
        bool IsEmpty() const
        {
            return( _items.IsEmpty() );
        }

        /*
         * how many keys the multimap holds; read without the lock.
         *
         * NOTE
         * Count() counts KEYS, and Wait() is tied to the same number - adding a
         * second value under an existing key changes neither. the value counts
         * live in CountValues() below, and the name carries the unit on purpose
         */
        size_t Count() const
        {
            return( _items.Count() );
        }

        /*
         * how many values are stored under one key: the primary value plus its
         * chain, 0 when the key is not there. O( chain ) - the chain is a bare
         * sll::list and holds no count.
         * keepOrder is true: asking a question must not reorder the container
         */
        size_t CountValues( const TKey& key ) const
        {
            uint32_t count = 0;

            _items.Lock();
            {

                if( entry_t *entry_p = find( key, true ); entry_p != nullptr )
                {
                    ++count;

                    for( subentry_t *sub_p = entry_p->children.GetHead(); sub_p != nullptr;
                                     sub_p = entry_p->children.GetNext( sub_p ) )
                    {
                        ++count;
                    }

                }

            }
            _items.Unlock();

            return( count );
        }

        /*
         * how many values the whole container holds. O( total ) - deliberately
         * a walk and not a maintained counter: the count would have to be kept
         * in step in a dozen places, and a wrong count is worse than a slow one
         */
        size_t CountValues() const
        {
            uint32_t count = 0;

            _items.Lock();
            {

                for( entry_t *entry_p = _items.GetHead(); entry_p != nullptr; entry_p = _items.GetNext( entry_p ) )
                {
                    ++count;

                    for( subentry_t *sub_p = entry_p->children.GetHead(); sub_p != nullptr;
                                     sub_p = entry_p->children.GetNext( sub_p ) )
                    {
                        ++count;
                    }

                }

            }
            _items.Unlock();

            return( count );
        }

        /*
         * removes every key with all its values.
         */
        void Purge()
        {
            _items.Lock();
            {

                for( entry_t *entry_p = _items.GetHead(); entry_p != nullptr; entry_p = _items.GetHead() )
                {
                    removeAll( entry_p );
                }

            }
            _items.Unlock();
        }

        /*
         * waits until the multimap holds a key, as mA::dll::list::Wait(): true
         * then, false after timeout ticks, Abort() or an abort of the waiting
         * task. a further value under a key that is there does not count.
         */
        bool Wait( uint32_t timeout = mT::timeout::INFINITE ) const
        {
            return( _items.Wait( timeout ) );
        }

        /*
         * resumes every task waiting in Wait(): their Wait() returns false. the
         * keys and values stay.
         */
        void Abort() const
        {
            _items.Abort();
        }

        /*
         * takes the lock of the multimap, the one every call takes, to bracket
         * several calls; it is the lock of its list, see mA::dll::list::Lock().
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

        /*
         * the primary value of key, by reference. a missing key is added, its
         * value value-initialised - at the tail with TAIL, at the head otherwise;
         * a hit always moves as ORDER says. the reference points into the entry
         * and stays valid until the key is removed, but it is used after the lock
         * is released (see the NOTE below). the memory for a new key must be
         * there.
         */
        TValue& operator [] ( const TKey& key )
        {
            entry_t *entry_p;

            _items.Lock();
            {

                if( entry_p = find( key ); entry_p == nullptr )
                {

                    if constexpr ( ORDER == setorder::TAIL )
                    {
                        entry_p  = _items.AddTail();
                    }
                    else
                    {
                        entry_p  = _items.AddHead();
                    }

                    entry_p->key   = key;
                    entry_p->value = TValue();  // value-initialize: a trivially default-constructible
                }                               // TValue would otherwise be indeterminate here

            }
            _items.Unlock();

            /*
             * NOTE
             * the reference points into the node and is handed out after the
             * lock is released - that is inherent to operator[], which must
             * return TValue& for m[key] = v to work at all. use Get()/Set()
             * where the copy has to be taken under the lock
             */
            return( entry_p->value );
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
         * removes the primary value of the entry: the first further value takes
         * its place, or the entry goes when it has none. takes no lock.
         */
        void remove( entry_t *entry_p )
        {

            if( entry_p->children.IsEmpty() )
            {
                _items.Remove( entry_p );
            }
            else
            {
                subentry_t *sub_p = entry_p->children.RemoveHead();
                entry_p->value    = std::move( sub_p->value );

                sub_p->~subentry_t();
                this->_d( sub_p );
            }

        }

        /*
         * removes the entry with all its values and returns how many values that
         * were. takes no lock.
         */
        uint32_t removeAll( entry_t *entry_p )
        {
            uint32_t removed = 0;

            for( subentry_t *sub_p = entry_p->children.RemoveHead(); sub_p != nullptr; sub_p = entry_p->children.RemoveHead() )
            {
                sub_p->~subentry_t();
                this->_d( sub_p );

                ++removed;
            }

            ++removed;
            _items.Remove( entry_p );

            return( removed );
        }

        /*
         * adds a new entry with key and value, at the tail when back is true, at
         * the head otherwise, without a search; nullptr when its memory cannot be
         * had. takes no lock.
         */
        template<typename QKey, typename QValue>
        entry_t *push( QKey&& key, QValue&& value, bool back )
        {
            entry_t *entry_p;

            if( entry_p = ( back ) ? _items.AddTail() : _items.AddHead(); entry_p != nullptr )
            {
                entry_p->key     = std::forward<QKey>( key );
                entry_p->value   = std::forward<QValue>( value );
            }

            return( entry_p );
        }

        /*
         * deep copy of another multimap into the list into: every key of other
         * with all its values, in its order. when memory runs out the copy is
         * incomplete: a key that cannot be had ends it, a value that cannot be
         * had ends its chain.
         *
         * a plain _items = other._items does NOT work here: sll::list
         * assigns by transfer, not by copy (__sll.hpp), which makes the
         * implicitly generated entry_t::operator= a non const one that
         * MOVES the children list - the source would silently lose all
         * of its subentries.
         *
         * entries and children are appended at the tail, so the order of
         * the source is reproduced exactly, whatever ORDER is.
         *
         * only the source is locked. into is the list of a multimap under
         * construction or the list of its own that operator = fills: no
         * other task sees it. holding both locks at once would open an ABBA
         * deadlock between two multimaps.
         */
        void copyFrom( const multimap& other, mA::sta::dll::list<entry_t, A>& into )
        {
            other._items.Lock();
            {

                for( entry_t *src_p = other._items.GetHead(); src_p != nullptr; src_p = other._items.GetNext( src_p ) )
                {
                    entry_t *entry_p;

                    if( entry_p = into.AddTail(); entry_p == nullptr )
                    {
                        break;
                    }

                    entry_p->key   = src_p->key;
                    entry_p->value = src_p->value;

                    for( subentry_t *sub_p = src_p->children.GetHead(); sub_p != nullptr; sub_p = src_p->children.GetNext( sub_p ) )
                    {

                        if( add( entry_p, sub_p->value, true ) == nullptr )
                        {
                            break;
                        }

                    }

                }

            }
            other._items.Unlock();
        }

        /*
         * puts value under the entry: at the end of its chain when back is true,
         * otherwise in front of all, as the new primary value. nullptr when its
         * memory cannot be had - nothing changed then. takes no lock.
         */
        template<typename QValue>
        subentry_t *add( entry_t *entry_p, QValue&& value, bool back )
        {
            subentry_t *sub_p;

            if( sub_p = (subentry_t *) this->_a( sizeof( subentry_t ) ); sub_p != nullptr )
            {
                new( sub_p ) subentry_t(); sub_p->value = std::forward<QValue>( value );

                if( back )
                {
                    entry_p->children.AddTail( sub_p );
                }
                else
                {
                    std::swap( entry_p->value, sub_p->value );
                    entry_p->children.AddHead( sub_p );
                }

            }

            return( sub_p );
        }

    public:
        /*
         * writes the number of keys and for each the key, its primary value, the
         * number of further values and those, head first, under the lock.
         */
        virtual void serialize( ISerializer& s ) const override
        {
            _items.Lock();
            {
                s << (uint32_t) Count();

                for( iterator it = GetFirst(); it != nullptr; it = GetNext( it ) )
                {
                    uint32_t children = 0;

                    for( subentry_t *sub_p = it->children.GetHead(); sub_p != nullptr; sub_p = it->children.GetNext( sub_p ) )
                    {
                        ++children;
                    }

                    s << it->key;
                    s << it->value;
                    s << children;

                    for( subentry_t *sub_p = it->children.GetHead(); sub_p != nullptr; sub_p = it->children.GetNext( sub_p ) )
                    {
                        s << sub_p->value;
                    }

                }

            }
            _items.Unlock();
        }

        /*
         * replaces the content with that in s, in the order written, under the
         * lock: reads the number of keys - when it does not come whole the
         * multimap stays as it was - and for each the key, its primary value and
         * the further values. a number of further values that does not come
         * whole counts as none, and what the stream no longer holds comes out as
         * TKey() and TValue(); the memory for every key and value must be there.
         */
        virtual void deserialize( ISerializer& s ) override
        {
            _items.Lock();
            {
                uint32_t count;

                /*
                 * a count that did not come whole leaves the multimap as it was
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
                        TKey     key   = TKey();
                        TValue   value = TValue();
                        uint32_t children;

                        s >> key;
                        s >> value;

                        entry_t *entry_p = push( std::move( key ), std::move( value ), true );

                        /*
                         * a number of children that did not come whole means none
                         */
                        if( s.ReadRaw( &children, sizeof( children ) ) != sizeof( children ) )
                        {
                            children = 0;
                        }

                        for( ; children != 0; --children )
                        {
                            s >> value;
                            add( entry_p, std::move( value ), true );
                        }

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

