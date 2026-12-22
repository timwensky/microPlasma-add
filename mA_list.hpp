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
 * microPlasma add-on: mA::list
 *
 ******************************************************************************/
#ifndef __mA_list_HPP__
#define __mA_list_HPP__

/**
 * include files
 *******************************************************************************
 */
#include <cstddef>
#include <type_traits>
#include <utility>
#include <vector>
#include "microPlasma.hpp"
#include "mA_allocator.hpp"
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
namespace dll
{

/*
 * list - a doubly linked list of objects, with a count that tasks can wait on
 *
 * the items live in nodes from the allocator policy A - A = void takes the
 * global operator new/delete, which the kernel routes to its heap - and the
 * list hands them out as plain T *. such a handle is a pointer into a node and
 * is stale once its item is removed. the calls that take a handle recognise
 * most stale handles by a stamp in the node and by the list it is linked
 * into, but that is a check over freed memory, not a guarantee. a list of
 * another policy, list<T, A>, is a list<T> and brings only its constructors:
 * code written for the default policy takes a list of every policy.
 *
 * slot-first calls - AddHead(), AddTail(), InsertBefore( p ), InsertAfter( p )
 * - return a fresh, default-constructed slot that is already linked and
 * counted: fill it under Lock() if another task may take it. value-first
 * calls - AddHead( v ), AddTail( v ), InsertBefore( p, v ), InsertAfter( p, v )
 * - assign v into such a slot under the same lock.
 *
 * the count is an mP::integral<uint32_t>, and its lock is the lock of the
 * list: the calls that read or change the items take it (a copy takes that of
 * the other list and then its own, never both at once), Lock() and Unlock()
 * bracket several calls, and Wait() blocks until the list holds an item.
 * Count() and IsEmpty() read without the lock. T must be default
 * constructible and copy assignable (see the REQUIREMENT below), and the list
 * serialises itself: T must be serialisable, a list of pointers does not
 * compile.
 *
 * NOTE
 * Remove() and Contains() with a pointer are templates that take only a
 * pointer to T or to a class derived from T. so a number - 0 too, which would
 * also be a null pointer constant - goes to the form with const T&: on a
 * list<uint32_t>, Remove( 0 ) removes the item 0
 */
template<class T, class A = void>
class list;

template<class T>
class list<T, void>: public ISerializable, public allocator<void>
{
    public:
        /*
         * the node of one item: the links, the item and a stamp that tells a live
         * node from a destroyed one.
         */
        struct node_t: public ::dll::node<node_t>
        {
            T        item;
            uint32_t marker;

            /*
             * a node with a default-constructed item, stamped live.
             */
            node_t()
                : marker( 0x57793730 ) { }

            ~node_t()
            {
                marker = 0xdeadbeef;
            }

            /*
             * true when the stamp is that of a live node.
             */
            bool valid() const
            {
                return( marker == 0x57793730 );
            }

        };

    private:
        /*
         * does T have an operator == ?
         *
         * Contains( const T * ) promises a pointer comparison plus an
         * ADDITIONAL content comparison "if operator == of T exists". without
         * this trait the content test was unconditional, which made the
         * operator a hard requirement for every T stored in a list
         */
        template<class Q, class = void>
        struct has_equal: std::false_type { };

        template<class Q>
        struct has_equal<Q, std::void_t<decltype( std::declval<const Q&>() == std::declval<const Q&>() )>>
            : std::true_type { };

    public:
        /*
         * creates an empty list.
         */
        list()
        {
        }

        virtual ~list()
        {
            purge();
        }

        /*
         * copies the items of other, in its order, under the lock of other - that
         * of a sta:: list as well, see CopyList(). an item whose node cannot be
         * had is left out.
         */
        list( const list& other )
            : list( other, &::operator new, &::operator delete )
        {
        }

    protected:
        /*
         * an empty list with its nodes taken from a and given back to d: the
         * constructors of list<T, A> hand over the functions of A.
         */
        list( allocator_t a, deallocator_t d )
        {
            setPolicy( a, d );
        }

        /*
         * as the copy constructor, with the nodes of the copy taken from a and
         * given back to d.
         */
        list( const list& other, allocator_t a, deallocator_t d )
        {
            setPolicy( a, d );

            other.Lock();
            {

                for( T *item_p = other.getHead(); item_p != nullptr; item_p = other.getNext( item_p ) )
                {
                    addTail( *item_p );
                }

            }
            other.Unlock();
        }

    public:
        /*
         * takes over the items of other, with their nodes and the allocator that
         * made them: the handles stay valid and belong to this list now, other is
         * empty. no lock is taken.
         *
         * Move constructor / move assignment
         *
         * Both move operations do NOT take a lock on 'other'. The caller
         * is responsible for ensuring that 'other' is not concurrently
         * accessed by any other thread for the duration of the move; an
         * xvalue passed via std::move() is, by convention, no longer
         * observed by its previous owner.
         *
         * The move assignment swaps the nodes between *this and 'other'
         * via dll::list's friend swap(), which relinks the _list_p
         * back-pointers of both sides.
         */
        list( list&& other )
        {
            this->_items = other._items;
            setPolicy( other._a, other._d );

            uint32_t o = other._counter;
            this->_counter.Assign( o );
            other._counter.Assign( 0 );
        }

        /*
         * as CopyList( other ); returns this list.
         */
        const list& operator = ( const list& other )
        {
            CopyList( other );

            return( *this );
        }

        /*
         * swaps the items of this list and other, each with the allocator that
         * made them, under the lock of this list only: other holds the old items
         * then. both counts change with them, and a task in Wait() on either
         * list is resumed as by any other change. returns this list.
         */
        const list& operator = ( list&& other )
        {
            innerLock();
            {
                swap( this->_items, other._items );
                mA::allocator_t     a = this->_a; this->_a = other._a; other._a = a;
                mA::deallocator_t   d = this->_d; this->_d = other._d; other._d = d;

                uint32_t c = this->_counter;
                uint32_t o = other._counter;
                this->_counter = o;
                other._counter = c;
            }
            innerUnlock();

            return( *this );
        }

        /*
         * as CompareList( other ).
         */
        bool operator == ( const list& other ) const
        {
            return( CompareList( other ) );
        }

        /*
         * as !CompareList( other ).
         */
        bool operator != ( const list& other ) const
        {
            return( !CompareList( other ) );
        }

        /*
         * the head item, nullptr when the list is empty.
         */
        T *GetHead() const
        {
            T *item_p;

            innerLock();
            {
                item_p = getHead();
            }
            innerUnlock();

            return( item_p );
        }

        /*
         * moves the head item into item and removes it. true when there was one;
         * false, item unchanged, when the list is empty.
         */
        bool RemoveHead( T& item )
        {
            bool success;

            innerLock();
            {
                node_t *node_p = this->_items.RemoveHead();

                if( success = ( node_p != nullptr ); success )
                {
                    item = std::move( node_p->item );

                    --this->_counter;
                    deleteNode( node_p );
                }

            }
            innerUnlock();

            return( success );
        }

        /*
         * removes and destroys the head item. true when there was one, false when
         * the list is empty.
         */
        bool RemoveHead()
        {
            bool success;

            innerLock();
            {
                node_t *node_p = this->_items.RemoveHead();

                if( success = ( node_p != nullptr ); success )
                {
                    --this->_counter;
                    deleteNode( node_p );
                }

            }
            innerUnlock();

            return( success );
        }

        /*
         * the tail item, nullptr when the list is empty.
         */
        T *GetTail() const
        {
            T *item_p;

            innerLock();
            {
                item_p = getTail();
            }
            innerUnlock();

            return( item_p );
        }

        /*
         * as RemoveHead( item ), at the tail.
         */
        bool RemoveTail( T& item )
        {
            bool success;

            innerLock();
            {
                node_t *node_p = this->_items.RemoveTail();

                if( success = ( node_p != nullptr ); success )
                {
                    item = std::move( node_p->item );

                    --this->_counter;
                    deleteNode( node_p );
                }

            }
            innerUnlock();

            return( success );
        }

        /*
         * as RemoveHead(), at the tail.
         */
        bool RemoveTail()
        {
            bool success;

            innerLock();
            {
                node_t *node_p = this->_items.RemoveTail();

                if( success = ( node_p != nullptr ); success )
                {
                    --this->_counter;
                    deleteNode( node_p );
                }

            }
            innerUnlock();

            return( success );
        }

        /*
         * the item after item_p; at the tail nullptr, or the head with roundrobin
         * true. nullptr also when item_p is nullptr or not an item of this list.
         */
        T *GetNext( const T *item_p, bool roundrobin = false ) const
        {
            T *next_p;

            innerLock();
            {
                next_p = getNext( item_p, roundrobin );
            }
            innerUnlock();

            return( next_p );
        }

        /*
         * the item before item_p; at the head nullptr, or the tail with roundrobin
         * true. nullptr also when item_p is nullptr or not an item of this list.
         */
        T *GetPrev( const T *item_p, bool roundrobin = false ) const
        {
            T *prev_p;

            innerLock();
            {
                prev_p = getPrev( item_p, roundrobin );
            }
            innerUnlock();

            return( prev_p );
        }

        /*
         * copies the head item into head and returns its handle; nullptr, head
         * unchanged, when the list is empty.
         */
        T *CopyHead( T& head ) const
        {
            node_t *node_p;

            innerLock();
            {

                if( node_p = this->_items.GetHead(); node_p != nullptr )
                {
                    head = node_p->item;
                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as CopyHead( tail ), at the tail.
         */
        T *CopyTail( T& tail ) const
        {
            node_t *node_p;

            innerLock();
            {

                if( node_p = this->_items.GetTail(); node_p != nullptr )
                {
                    tail = node_p->item;
                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * copies the item after item_p into next and returns its handle; nullptr,
         * next unchanged, when item_p is the tail or not an item of this list.
         */
        T *CopyNext( const T *item_p, T& next ) const
        {
            node_t *node_p;

            innerLock();
            {

                if( node_p = getNode( item_p ); node_p != nullptr )
                {

                    if( node_p = this->_items.GetNext( node_p ); node_p != nullptr )
                    {
                        next = node_p->item;
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as CopyNext( item_p, prev ), with the item before item_p.
         */
        T *CopyPrev( const T *item_p, T& prev ) const
        {
            node_t *node_p;

            innerLock();
            {

                if( node_p = getNode( item_p ); node_p != nullptr )
                {

                    if( node_p = this->_items.GetPrev( node_p ); node_p != nullptr )
                    {
                        prev = node_p->item;
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * copies every item, head first, into a std::vector, under the lock. the
         * vector takes its memory from the global operator new, not from A.
         */
        std::vector<T> ToArray() const
        {
            std::vector<T> array;

            innerLock();
            {
                array.reserve( Count() );

                for( T *item_p = getHead(); item_p != nullptr; item_p = getNext( item_p ) )
                {
                    array.push_back( *item_p );
                }

            }
            innerUnlock();

            return( array );
        }

        /*
         * replaces the items with copies of those of other, in its order; a list
         * copied onto itself stays as it is. two steps, never two locks at once:
         * the copies are made under the lock of other, in nodes from the
         * allocator of this list, and then replace the items under the lock of
         * this list; the old items are destroyed after that, outside both locks.
         * a sta:: list takes these two locks as well: the two steps cannot be
         * bracketed from outside. a cycle of locks arises only when two tasks
         * each hold one of the two lists with Lock() and copy them onto each
         * other crosswise (see mP::lock). an item whose node cannot be had is
         * left out - the old items are gone then all the same.
         */
        void CopyList( const list& other )
        {
            /*
             * NOTE
             * a list copied onto itself keeps its nodes: the handles into it
             * stay valid.
             */
            if( this == &other )
            {
                return;
            }

            chain_t  chain;
            uint32_t count;

            other.Lock();
            {
                count = copyNodes( other, chain );
            }
            other.Unlock();

            Lock();
            {
                exchange( chain, count );
            }
            Unlock();

            deleteNodes( chain );
        }

        /*
         * true when both lists hold as many items and these are equal pairwise,
         * head first, by operator == of T. holds both locks, taken in a fixed
         * order - first that of the list at the lower address -, and allocates
         * nothing. a cycle of locks is still possible when a task holds one of
         * the two lists with Lock() while it compares, and another task does the
         * same the other way round.
         */
        bool CompareList( const list& other ) const
        {
            bool equal = true;

            /*
             * whichever of the two lists is called, the same lock comes first:
             * two tasks comparing the same lists crosswise cannot hold one each
             */
            const list *lower_p = std::less<const list *>()( this, &other ) ? this : &other;
            const list *upper_p = ( lower_p == this ) ? &other : this;

            lower_p->innerLock(); upper_p->innerLock();
            {

                if( equal = ( Count() == other.Count() ); equal )
                {
                    T *first_p  = getHead();
                    T *second_p = other.getHead();

                    while( first_p != nullptr )
                    {

                        if( equal = ( *first_p == *second_p ); !equal )
                        {
                            break;
                        }

                        first_p  = getNext( first_p );
                        second_p = other.getNext( second_p );
                    }

                }

            }
            upper_p->innerUnlock(); lower_p->innerUnlock();

            return( equal );
        }

        /*
         * makes item_p the head by turning the ring: the items in front of it
         * follow the old tail, in their order. nothing is allocated, the handles
         * stay valid. nothing happens when item_p is not an item of this list.
         */
        void SetHead( const T *item_p )
        {
            innerLock();
            {

                if( node_t *node_p = getNode( item_p ); node_p != nullptr )
                {
                    this->_items.SetHead( node_p );
                }

            }
            innerUnlock();
        }

        /*
         * moves the item item_p to the head; the others keep their order. its
         * node is relinked, so the handle stays valid. nothing happens when
         * item_p is not an item of this list.
         */
        void MoveHead( const T *item_p )
        {
            innerLock();
            {

                if( node_t *node_p = getNode( item_p ); node_p != nullptr )
                {
                    this->_items.Remove( node_p );
                    this->_items.AddHead( node_p );
                }

            }
            innerUnlock();
        }

        /*
         * as MoveHead( item_p ), to the tail.
         */
        void MoveTail( const T *item_p )
        {
            innerLock();
            {

                if( node_t *node_p = getNode( item_p ); node_p != nullptr )
                {
                    this->_items.Remove( node_p );
                    this->_items.AddTail( node_p );
                }

            }
            innerUnlock();
        }

        /*
         * true when the list holds no item; read without the lock.
         */
        bool IsEmpty() const
        {
            return( this->_items.IsEmpty() );
        }

        /*
         * waits until the list holds an item; returns at once if it does. takes
         * nothing and does not take the lock. every change of the count resumes
         * every waiting task: with two of them, RemoveHead() of the second may
         * find the list empty again.
         * true when the list holds an item; false when it stayed empty for
         * timeout ticks - with timeout NONE at once -, after Abort() on the list,
         * or when the waiting task was aborted.
         */
        bool Wait( uint32_t timeout = mT::timeout::INFINITE ) const
        {
            return( this->_counter.Wait( timeout ) == mT::result::OK );
        }

        /*
         * links a fresh, default-constructed slot at the head and returns it;
         * nullptr when its node cannot be had - the list is unchanged then. the
         * slot counts at once: Wait() returns and another task can take it before
         * it is filled. fill it under Lock() if that may happen.
         */
        T *AddHead()
        {
            T *item_p;

            innerLock();
            {
                item_p = addHead();
            }
            innerUnlock();

            return( item_p );
        }

        /*
         * puts a copy of item at the head - moved in, if it can be: a fresh slot
         * is linked and item assigned to it, in one step under the lock. true when
         * item is in; false when its node cannot be had - the list is unchanged.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        bool AddHead( Q&& item )
        {
            bool success;

            innerLock();
            {
                success = addHead( std::forward<Q>( item ) );
            }
            innerUnlock();

            return( success );
        }

        /*
         * as AddHead(), at the tail.
         */
        T *AddTail()
        {
            T *item_p;

            innerLock();
            {
                item_p = addTail();
            }
            innerUnlock();

            return( item_p );
        }

        /*
         * as AddHead( item ), at the tail.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        bool AddTail( Q&& item )
        {
            bool success;

            innerLock();
            {
                success = addTail( std::forward<Q>( item ) );
            }
            innerUnlock();

            return( success );
        }

        /*
         * removes the item item_p and destroys it; the handle is stale from then
         * on. nothing happens when item_p is nullptr or not an item of this list.
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        void Remove( const U *item_p )
        {
            innerLock();
            {

                if( node_t *node_p = getNode( item_p ); node_p != nullptr )
                {
                    --this->_counter;
                    this->_items.Remove( node_p );

                    deleteNode( node_p );
                }

            }
            innerUnlock();
        }

        /*
         * removes and destroys the first item, from the head, that equals item by
         * operator == of T; nothing happens when none does.
         */
        void Remove( const T& item )
        {
            innerLock();
            {

                if( T *found_p = Find( item ); found_p != nullptr )
                {
                    node_t *node_p = getNode( found_p );

                    --this->_counter;
                    this->_items.Remove( node_p );

                    deleteNode( node_p );
                }

            }
            innerUnlock();
        }

        /*
         * links a fresh, default-constructed slot in front of item_p and returns
         * it; it counts at once, as with AddHead(). nullptr when item_p is not an
         * item of this list or the node cannot be had - the list is unchanged.
         */
        T *InsertBefore( const T *item_p )
        {
            node_t *node_p = nullptr;

            innerLock();
            {

                if( node_t *befr_p = getNode( item_p ); befr_p != nullptr )
                {

                    if( node_p = newNode(); node_p != nullptr )
                    {
                        this->_items.InsertBefore( befr_p, node_p );
                        ++this->_counter;
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as InsertBefore( befr_p ), and assigns item to the slot under the same
         * lock. true when item is in, false when not.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        bool InsertBefore( const T *befr_p, Q&& item )
        {
            T *item_p;

            innerLock();
            {

                if( item_p = InsertBefore( befr_p ); item_p != nullptr )
                {
                    *item_p = std::forward<Q>( item );
                }

            }
            innerUnlock();

            return( item_p != nullptr );
        }

        /*
         * as InsertBefore( item_p ), behind item_p.
         */
        T *InsertAfter( const T *item_p )
        {
            node_t *node_p = nullptr;

            innerLock();
            {

                if( node_t *aftr_p = getNode( item_p ); aftr_p != nullptr )
                {

                    if( node_p = newNode(); node_p != nullptr )
                    {
                        this->_items.InsertAfter( aftr_p, node_p );
                        ++this->_counter;
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as InsertBefore( aftr_p, item ), behind aftr_p.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        bool InsertAfter( const T *aftr_p, Q&& item )
        {
            T *item_p;

            innerLock();
            {

                if( item_p = InsertAfter( aftr_p ); item_p != nullptr )
                {
                    *item_p = std::forward<Q>( item );
                }

            }
            innerUnlock();

            return( item_p != nullptr );
        }

        /*
         * how many items the list holds; read without the lock.
         */
        size_t Count() const
        {
            return( (uint32_t) this->_counter );
        }

        /*
         * the first item, from the head, for which predicate returns true; nullptr
         * when there is none. predicate runs under the lock and must not add or
         * remove items.
         */
        T *Find( const std::function<bool (T *)>& predicate ) const
        {
            node_t *node_p;

            innerLock();
            {

                for( node_p = this->_items.GetHead(); node_p != nullptr; node_p = this->_items.GetNext( node_p ) )
                {

                    if( predicate( &node_p->item ) )
                    {
                        break;
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * the first item, from the head, that equals item by operator == of T;
         * nullptr when none does.
         *
         * CAUTION
         * content comparison, not pointer comparison
         */
        T *Find( const T& item ) const
        {
            node_t *node_p;

            innerLock();
            {

                for( node_p = this->_items.GetHead(); node_p != nullptr; node_p = this->_items.GetNext( node_p ) )
                {

                    if( node_p->item == item )
                    {
                        break;
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * the position of the first item that equals item by operator == of T,
         * counted from the head, which is 0; -1 when none does.
         */
        int32_t IndexOf( const T& item ) const
        {
            int32_t index = 0;
            node_t *node_p;

            innerLock();
            {

                for( node_p = this->_items.GetHead(); node_p != nullptr; node_p = this->_items.GetNext( node_p ), ++index )
                {

                    if( node_p->item == item )
                    {
                        break;
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? index : -1 );
        }

        /*
         * the item at position index, counted from the head, which is 0; nullptr
         * when index is not below Count(). walks from the head.
         */
        T *GetAt( size_t index ) const
        {
            node_t *node_p = nullptr;

            innerLock();
            {

                if( index < Count() )
                {
                    node_p = this->_items.GetHead();

                    for( uint32_t i = 1; i <= index; ++i )
                    {
                        node_p = this->_items.GetNext( node_p );
                    }

                }

            }
            innerUnlock();

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * true when item_p points to an item of this list, or - when T has an
         * operator == - when an item equals *item_p; item_p must not be nullptr
         * then.
         *
         * CAUTION
         * pointer comparison,
         * additional content comparison if operator == of T exists
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        bool Contains( const U *item_p ) const
        {
            node_t *node_p;

            innerLock();
            {

                for( node_p = this->_items.GetHead(); node_p != nullptr; node_p = this->_items.GetNext( node_p ) )
                {

                    if( &node_p->item == item_p )
                    {
                        break;
                    }

                    if constexpr ( has_equal<T>::value )
                    {

                        if( node_p->item == *item_p )
                        {
                            break;
                        }

                    }

                }

            }
            innerUnlock();

            return( node_p != nullptr );
        }

        /*
         * true when an item equals item by operator == of T.
         *
         * CAUTION
         * content comparison, not pointer comparison
         */
        bool Contains( const T& item ) const
        {
            node_t *node_p;

            innerLock();
            {

                for( node_p = this->_items.GetHead(); node_p != nullptr; node_p = this->_items.GetNext( node_p ) )
                {

                    if( node_p->item == item )
                    {
                        break;
                    }

                }

            }
            innerUnlock();

            return( node_p != nullptr );
        }

        /*
         * removes and destroys every item; tasks waiting in Wait() keep waiting.
         */
        void Purge()
        {
            innerLock();
            {
                purge();
            }
            innerUnlock();
        }

        /*
         * resumes every task waiting in Wait(): their Wait() returns false. the
         * items stay.
         */
        void Abort() const
        {
            this->_counter.Abort();
        }

        /*
         * takes the lock of the list, the one every call takes inside, to bracket
         * several calls into one step. it is the lock of an mP::object (see
         * mP::lock): recursive, with priority inheritance, without a timeout, and
         * broken as soon as the task that holds it waits. a sta:: list takes it
         * as well.
         */
        void Lock() const
        {
            this->_counter.Lock();
        }

        /*
         * gives back one Lock() of the calling task.
         */
        void Unlock() const
        {
            this->_counter.Unlock();
        }

    protected:
        /*
         * as GetHead(), without the lock.
         */
        T *getHead() const
        {
            node_t *node_p = this->_items.GetHead();
            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as GetTail(), without the lock.
         */
        T *getTail() const
        {
            node_t *node_p = this->_items.GetTail();
            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as GetNext( item_p, roundrobin ), without the lock.
         */
        T *getNext( const T *item_p, bool roundrobin = false ) const
        {

            if( node_t *node_p = getNode( item_p ); node_p != nullptr )
            {

                if( node_p = this->_items.GetNext( node_p ); node_p != nullptr )
                {
                    return( &node_p->item );
                }
                else if( roundrobin )
                {
                    return( getHead() );
                }

            }

            return( nullptr );
        }

        /*
         * as GetPrev( item_p, roundrobin ), without the lock.
         */
        T *getPrev( const T *item_p, bool roundrobin = false ) const
        {

            if( node_t *node_p = getNode( item_p ); node_p != nullptr )
            {

                if( node_p = this->_items.GetPrev( node_p ); node_p != nullptr )
                {
                    return( &node_p->item );
                }
                else if( roundrobin )
                {
                    return( getTail() );
                }

            }

            return( nullptr );
        }

        /*
         * as AddHead(), without the lock.
         */
        T *addHead()
        {
            node_t *node_p;

            if( node_p = newNode(); node_p != nullptr )
            {
                this->_items.AddHead( node_p );
                ++this->_counter;
            }

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as AddHead( item ), without the lock.
         */
        template<typename Q>
        bool addHead( Q&& item )
        {
            T *item_p;

            if( item_p = addHead(); item_p != nullptr )
            {
                *item_p = std::forward<Q>( item );
            }

            return( item_p != nullptr );
        }

        /*
         * as AddTail(), without the lock.
         */
        T *addTail()
        {
            node_t *node_p;

            if( node_p = newNode(); node_p != nullptr )
            {
                this->_items.AddTail( node_p );
                ++this->_counter;
            }

            return( ( node_p != nullptr ) ? &node_p->item : nullptr );
        }

        /*
         * as AddTail( item ), without the lock.
         */
        template<typename Q>
        bool addTail( Q&& item )
        {
            T *item_p;

            if( item_p = addTail(); item_p != nullptr )
            {
                *item_p = std::forward<Q>( item );
            }

            return( item_p != nullptr );
        }

        /*
         * as Purge(), without the lock.
         */
        void purge()
        {

            for( node_t *node_p = this->_items.RemoveHead(); node_p != nullptr; node_p = this->_items.RemoveHead() )
            {
                deleteNode( node_p );
            }

            this->_counter = 0;
        }

        /*
         * the node behind the handle item_p; nullptr when item_p is nullptr, or
         * when its node is not stamped live or not linked into this list. it
         * reads the node, freed memory for a stale handle.
         */
        node_t *getNode( const T *item_p ) const
        {

            if( item_p == nullptr )
            {
                return( nullptr );
            }

            /*
             * node_t holds the links of its base and members of its own, so it
             * is never standard layout, and offsetof is only conditionally
             * supported for it. the compilers microPlasma builds with support
             * it for a class without virtual bases and virtual functions,
             * which node_t is. GCC and Clang warn all the same; IAR does not
             * know their pragma and would warn about that instead
             */
        #if defined( __GNUC__ ) && !defined( __ICCARM__ )
            #pragma GCC diagnostic push
            #pragma GCC diagnostic ignored "-Winvalid-offsetof"
        #endif
            node_t *node_p = (node_t *) ( (uint8_t *) item_p - offsetof( node_t, item ) );
        #if defined( __GNUC__ ) && !defined( __ICCARM__ )
            #pragma GCC diagnostic pop
        #endif

            if( !node_p->valid() )
            {
                return( nullptr );
            }

            if( node_p->List() != &this->_items )
            {
                return( nullptr );
            }

            return( node_p );
        }

        /*
         * destroys the node with its item and gives its memory back to the
         * allocator; it must be unlinked and no longer counted.
         */
        void deleteNode( node_t *node_p )
        {
            /*
             * destruct node
             */
            node_p->~node_t();

            /*
             * delete node
             */
            this->_d( node_p );
        }

        /*
         * a fresh node from the allocator, with a default-constructed item,
         * neither linked nor counted; nullptr when the allocator has no memory.
         *
         * REQUIREMENT ON T, AND HOW TO LIFT IT
         *
         * T must be DefaultConstructible and CopyAssignable. node_t default
         * constructs its T member, and the value inserting AddHead( v ) /
         * AddTail( v ) / InsertBefore( p, v ) then ASSIGN into that slot -
         * they do not construct in place. deserialize() needs it too
         * ( "T t; s >> t;" ), and because that is a virtual override it is
         * instantiated with the vtable - so even a list that never inserts by
         * value cannot hold a T without a default constructor.
         *
         * this is deliberate and costs nothing here: the slot first API
         * ( AddTail() returning a T* to fill in ) is the one that matters for
         * expensive types, and it needs the default constructed slot anyway.
         *
         * SHOULD in place construction ever be wanted, it is four steps:
         *   1. give node_t a constrained forwarding constructor
         *      template<class Q, enable_if<!is_same<decay_t<Q>, node_t>>>
         *      explicit node_t( Q&& v ): item( std::forward<Q>( v ) ), marker( 0x57793730 ) { }
         *   2. add template<class Q> node_t *newNode( Q&& v ) that placement
         *      news node_t( std::forward<Q>( v ) )
         *   3. let addHead( Q&& ) / addTail( Q&& ) call it instead of
         *      newNode() followed by an assignment
         *   4. wrap the body of deserialize() in
         *      if constexpr ( std::is_default_constructible<T>::value )
         * the slot first entry points keep needing a default constructor by
         * design, so the requirement narrows rather than disappears
         */
        node_t *newNode()
        {
            node_t *node_p = (node_t *) this->_a( sizeof( node_t ) );

            if( node_p != nullptr )
            {
                new( node_p ) node_t();
            }

            return( node_p );
        }

        /*
         * a chain of nodes outside every list. a copy in two steps holds the new
         * items in it and, after exchange(), the old ones; it is no list object
         * and makes no object of the kernel.
         */
        using chain_t = ::dll::list<node_t>;

        /*
         * the first step of a copy, under the lock of other: copies of the items
         * of other, in its order, in nodes from the allocator of this list,
         * linked into chain and not counted. returns how many; an item whose node
         * cannot be had is left out. takes no lock.
         */
        uint32_t copyNodes( const list& other, chain_t& chain )
        {
            uint32_t count = 0;

            for( T *item_p = other.getHead(); item_p != nullptr; item_p = other.getNext( item_p ) )
            {

                if( node_t *node_p = newNode(); node_p != nullptr )
                {
                    node_p->item = *item_p;

                    chain.AddTail( node_p );
                    ++count;
                }

            }

            return( count );
        }

        /*
         * the second step, under the lock of this list: exchanges the items
         * against the nodes of chain, which holds the old items then, and sets
         * the count to count - a change resumes the tasks in Wait(). takes no
         * lock.
         */
        void exchange( chain_t& chain, uint32_t count )
        {
            swap( this->_items, chain );
            this->_counter = count;
        }

        /*
         * the last step, outside the locks: destroys every node of chain and
         * gives its memory back to the allocator.
         */
        void deleteNodes( chain_t& chain )
        {

            for( node_t *node_p = chain.RemoveHead(); node_p != nullptr; node_p = chain.RemoveHead() )
            {
                deleteNode( node_p );
            }

        }

    public:
        /*
         * writes Count() and then every item, head first, under Lock().
         */
        virtual void serialize( ISerializer& s ) const override
        {
            Lock();
            {
                s << (uint32_t) Count();

                for( T *item = getHead(); item != nullptr; item = getNext( item ) )
                {
                    s << *item;
                }

            }
            Unlock();
        }

        /*
         * replaces the items with those in s, under Lock(): reads the count - when
         * it does not come whole the list stays as it was - and appends that many
         * items in order. an item the stream no longer holds comes out as T(); an
         * item whose node cannot be had is left out.
         */
        virtual void deserialize( ISerializer& s ) override
        {
            uint32_t count;

            Lock();
            {
                /*
                 * a count that did not come whole leaves the list as it was
                 */
                if( s.ReadRaw( &count, sizeof( count ) ) == sizeof( count ) )
                {
                    purge();

                    for( uint32_t i = 0; i < count; ++i )
                    {
                        T t = T(); s >> t;

                        /*
                         * Use move-assignment only when T actually supports it.
                         * Some framework types (e.g. multimap::entry_t, which
                         * contains an sll::list) define only a non-const copy
                         * with steal-on-copy semantics and no move-assignment.
                         * For those, fall back to the copy path that always
                         * exists.
                         */
                        if constexpr ( std::is_move_assignable<T>::value )
                        {
                            addTail( std::move( t ) );
                        }
                        else
                        {
                            addTail( t );
                        }

                    }

                }

            }
            Unlock();
        }

    protected:
        mutable mP::integral<uint32_t> _counter;
        ::dll::list<node_t>            _items;

    protected:
        /*
         * takes the lock around one call of the list, as Lock(). a derived class
         * overrides it: mA::sta::dll::list leaves it empty.
         */
        mP_INLINE
        virtual void innerLock() const
        {
            this->_counter.Lock();
        }

        /*
         * gives that lock back, as Unlock(); empty in mA::sta::dll::list.
         */
        mP_INLINE
        virtual void innerUnlock() const
        {
            this->_counter.Unlock();
        }

};

/*
 * list<T, A> - a list whose nodes come from the policy A and go back to it
 *
 * it is a list<T> and brings only its constructors, which hand the functions of
 * A to the base, and its assignments. a copy makes its nodes with A, from a list
 * of any policy. the policy belongs to the nodes: "l = std::move( m )" with a
 * list<T> l swaps the policies of the two along with their items.
 */
template<class T, class A>
class list: public list<T, void>
{
    public:
        /*
         * creates an empty list.
         */
        list()
            : list<T, void>( &A::allocate, &A::deallocate )
        {
        }

        /*
         * copies the items of other, in its order, in nodes from A; an item whose
         * node cannot be had is left out.
         */
        list( const list& other )
            : list<T, void>( other, &A::allocate, &A::deallocate )
        {
        }

        /*
         * as above, from a list of any policy. explicit: code written for a list of
         * the policy A gets no copy of another list behind its back.
         */
        explicit list( const list<T, void>& other )
            : list<T, void>( other, &A::allocate, &A::deallocate )
        {
        }

        /*
         * takes over the items of other, as the move constructor of list<T> does;
         * other is empty.
         */
        list( list&& other )
            : list<T, void>( std::move( other ) )
        {
        }

        /*
         * as CopyList( other ); returns this list.
         */
        const list& operator = ( const list& other )
        {
            this->CopyList( other );
            return( *this );
        }

        /*
         * as above, from a list of any policy. a template that takes only a list:
         * "l = { }" goes to the move assignment.
         */
        template<class X, typename std::enable_if<std::is_base_of<list<T, void>, X>::value, void>::type* = nullptr>
        const list& operator = ( const X& other )
        {
            this->CopyList( other );
            return( *this );
        }

        /*
         * swaps the items with other, as the move assignment of list<T> does.
         */
        const list& operator = ( list&& other )
        {
            list<T, void>::operator = ( std::move( other ) );
            return( *this );
        }

};

};  // namespace dll

namespace sta::dll   // single-threaded add-ons
{
/*
 * single threaded list: mA::dll::list<T, A> without the lock around every
 * call - innerLock() and innerUnlock() are empty. Lock(), Unlock(), Wait()
 * and Abort() work as there, and serialize(), deserialize() and a copy - the
 * copy constructor and CopyList() - still take Lock(): the two steps of a
 * copy cannot be bracketed from outside. mA::set, mA::map and mA::multimap
 * are built on it and take its lock once around each call of their own.
 * WARNING
 * must not be used in multiple tasks at the same time, unless every use is
 * bracketed by Lock() and Unlock(). it binds to an mA::dll::list& without a
 * cast: the missing lock does not show in the type
 */
template<class T, class A = void>
class list;

template<class T>
class list<T, void>: public mA::dll::list<T, void>
{
    public:
        /*
         * creates an empty list.
         */
        list()
            : mA::dll::list<T, void>()
        {
        }

        /*
         * copies the items of other, in its order, under the lock of other, as
         * the copy constructor of mA::dll::list does; an item whose node cannot
         * be had is left out.
         */
        list( const list& other )
            : mA::dll::list<T, void>( other )
        {
        }

    protected:
        /*
         * as the two constructors above, with the nodes taken from a and given
         * back to d: the constructors of sta::dll::list<T, A> hand over the
         * functions of A.
         */
        list( allocator_t a, deallocator_t d )
            : mA::dll::list<T, void>( a, d )
        {
        }

        list( const list& other, allocator_t a, deallocator_t d )
            : mA::dll::list<T, void>( other, a, d )
        {
        }

    public:
        /*
         * takes over the items of other, as the move constructor of
         * mA::dll::list does.
         */
        list( list&& other )
            : mA::dll::list<T, void>( std::move( other ) )
        {
        }

        virtual ~list()
        {
        }

        /*
         * as CopyList( other ), with its two locks; returns this list.
         */
        const list& operator = ( const list& other )
        {
            return( (list&) mA::dll::list<T, void>::operator = ( other ) );
        }

        /*
         * as the move assignment of mA::dll::list, without a lock.
         */
        const list& operator = ( list&& other )
        {
            return( (list&) mA::dll::list<T, void>::operator = ( std::move( other ) ) );
        }

        /*
         * as CopyList( other ), from a list of any policy, with or without the
         * lock around every call. this and the next one are templates that take
         * only a list: "l = { }" goes to the move assignment above.
         */
        template<class X, typename std::enable_if<std::is_base_of<mA::dll::list<T, void>, X>::value, void>::type* = nullptr>
        const list& operator = ( const X& other )
        {
            return( (list&) mA::dll::list<T, void>::operator = ( other ) );
        }

        /*
         * as the move assignment of mA::dll::list, for an rvalue; no lock is taken.
         */
        template<class X, typename std::enable_if<std::is_base_of<mA::dll::list<T, void>, X>::value, void>::type* = nullptr>
        const list& operator = ( X&& other )
        {
            return( (list&) mA::dll::list<T, void>::operator = ( std::move( other ) ) );
        }

    protected:
        /*
         * the lock hooks of mA::dll::list, left empty: no lock around the calls.
         */
        mP_INLINE virtual void innerLock()   const { }
        mP_INLINE virtual void innerUnlock() const { }
};

/*
 * sta::dll::list<T, A> - a sta::dll::list whose nodes come from the policy A and
 * go back to it. it is a sta::dll::list<T> and brings only its constructors and
 * assignments, as the one of mA::dll does: code written for the default policy
 * takes it as a sta::dll::list and as a mA::dll::list.
 */
template<class T, class A>
class list: public list<T, void>
{
    public:
        /*
         * creates an empty list.
         */
        list()
            : list<T, void>( &A::allocate, &A::deallocate )
        {
        }

        /*
         * copies the items of other, in its order, in nodes from A; an item whose
         * node cannot be had is left out.
         */
        list( const list& other )
            : list<T, void>( other, &A::allocate, &A::deallocate )
        {
        }

        /*
         * as above, from a sta::dll::list of any policy; explicit, as there.
         */
        explicit list( const list<T, void>& other )
            : list<T, void>( other, &A::allocate, &A::deallocate )
        {
        }

        /*
         * takes over the items of other, as the move constructor of
         * mA::dll::list does.
         */
        list( list&& other )
            : list<T, void>( std::move( other ) )
        {
        }

        /*
         * as CopyList( other ); returns this list.
         */
        const list& operator = ( const list& other )
        {
            this->CopyList( other );
            return( *this );
        }

        /*
         * swaps the items with other, as the move assignment of mA::dll::list,
         * without a lock.
         */
        const list& operator = ( list&& other )
        {
            list<T, void>::operator = ( std::move( other ) );
            return( *this );
        }

        /*
         * as CopyList( other ), from a list of any policy, with or without the
         * lock around every call. this and the next one are templates that take
         * only a list, as those of sta::dll::list<T>.
         */
        template<class X, typename std::enable_if<std::is_base_of<mA::dll::list<T, void>, X>::value, void>::type* = nullptr>
        const list& operator = ( const X& other )
        {
            this->CopyList( other );
            return( *this );
        }

        /*
         * swaps the items with the rvalue other, a list of the same policy with the
         * lock around every call; no lock is taken.
         */
        template<class X, typename std::enable_if<std::is_same<mA::dll::list<T, A>, X>::value, void>::type* = nullptr>
        const list& operator = ( X&& other )
        {
            list<T, void>::operator = ( std::move( other ) );
            return( *this );
        }

};

};  // namespace sta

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

