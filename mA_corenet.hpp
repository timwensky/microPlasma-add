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
 * microplasma core network
 *
 ******************************************************************************/
#ifndef __mA_corenet_HPP__
#define __mA_corenet_HPP__

/**
 * include files
 *******************************************************************************
 */
#include "microPlasma.hpp"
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
/*
 * coremsg_t - a message on a corenet bus
 *
 * id is the routing mask - see corenet - and payload the content, of type T. a
 * message made without an id carries INVALID, every bit set: only a filter that
 * holds every bit lets it through.
 */
template<typename T>
struct coremsg_t
{
    static const uint64_t INVALID = UINT64_MAX;
    
    uint64_t id;
    T        payload;

    /*
     * a message with the id INVALID; payload is default-constructed - left
     * uninitialized for a T without a constructor.
     */
    coremsg_t()
        : id( INVALID )
    {
    }

    /*
     * a message with the id i; payload as with coremsg_t(). not explicit: an id
     * converts to a message.
     */
    coremsg_t( uint64_t i )
        : id( i )
    {
    }

    /*
     * a message with the id i and a copy of p.
     */
    coremsg_t( uint64_t i, const T& p )
        : id     ( i ),
          payload( p )
    {
    }

    /*
     * a copy of msg.
     */
    coremsg_t( const coremsg_t& msg )
        : id     ( msg.id ),
          payload( msg.payload )
    {
    }

    /*
     * takes msg over: the payload is moved, the id copied.
     */
    coremsg_t( coremsg_t&& msg )
        : id     ( std::move( msg.id ) ),
          payload( std::move( msg.payload ) )
    {
    }

    /*
     * copies id and payload of msg.
     */
    const coremsg_t& operator = ( const coremsg_t& msg )
    {
        id      = msg.id;
        payload = msg.payload;

        return( *this );
    }

    /*
     * as the copy, but the payload is moved.
     */
    const coremsg_t& operator = ( coremsg_t&& msg )
    {
        id      = std::move( msg.id );
        payload = std::move( msg.payload );

        return( *this );
    }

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
/*
 * corenet - a message bus whose participants are named by a type
 *
 * every instance of corenet<ID,T> reaches one program-wide participant list, so
 * no global object and no extern declaration is needed to reach the bus; it
 * joins the list with EnableListen(). a message carries a 64 bit id which is
 * used as a ROUTING BITMASK: Send() delivers it to every participant whose
 * filter matches, which makes broadcast, multicast and point to point the same
 * operation with a different mask.
 *
 * ID and T name the bus: every corenet<ID,T> of the program is on the same
 * bus, and T is the payload of its messages. two parts of a program that pick
 * the same pair share one bus; ID alone names nothing - corenet<1, int> and
 * corenet<1, float> are two buses.
 *
 * CAUTION
 * the participant list _nodeList is STATIC and shared by every instance of
 * corenet<ID,T>. it is mutated exclusively by join() and leave(), both of which
 * hold _lock, and it is walked by Send() under the same lock.
 *
 * corenet derives publicly from dll::node, as every participant of an intrusive
 * list in this system does, so the inherited node operations - Remove(), Next(),
 * Prev(), NextNoCheck(), PrevNoCheck(), List() - are reachable from application
 * code. DO NOT CALL THEM. they bypass _lock entirely: Remove() unlinks a
 * participant while another task may be walking the list inside Send(), and the
 * Next/Prev pair hands out raw neighbours that can be gone by the time they are
 * dereferenced. joining and leaving is the business of EnableListen(),
 * DisableListen() and the destructor, and nothing else.
 *
 * this is a contract, not a barrier - closing the base would neither be free
 * nor complete, since dll::list<T>::Remove() accepts any T* without checking
 * which list it belongs to.
 *
 * NOTE
 * Send() and Echo() with a pointer to the payload are templates that take only
 * a pointer to T or to a class derived from T. so a number - 0 too, which
 * would also be a null pointer constant - is a payload: on a
 * corenet<ID, uint32_t>, Send( id, 0 ) sends the payload 0
 */
template<uint32_t ID, typename T>
class corenet final: public ::dll::node<corenet<ID,T>>
{
    public:
        /*
         * a participant with the filter ~0, which lets every id through. it does
         * not listen until EnableListen(); Send() needs no listening.
         */
        corenet()
            : _filter( (uint64_t) ~0ull ),
              _q     ( nullptr )
        {
        }

        /*
         * as corenet(), with the filter given.
         */
        corenet( uint64_t filter )
            : _filter( filter ),
              _q     ( nullptr )
        {
        }

        /*
         * as DisableListen().
         */
        ~corenet()
        {

            if( _q != nullptr )
            {
                leave( this );
                delete _q; _q = nullptr;
            }

        }

        /*
         * each task owns its own corenet instance -- copy and move would
         * either alias the queue pointer (double-free) or corrupt the
         * static node list (intrusive dll::node base can only live in one
         * list at a time). both operations are intentionally disabled.
         */
        corenet( const corenet&  )                    = delete;
        corenet(       corenet&& )                    = delete;
        const corenet& operator = ( const corenet&  ) = delete;
        const corenet& operator = (       corenet&& ) = delete;

        /*
         * the filter.
         */
        uint64_t GetFilter() const
        {
            return( _filter );
        }

        /*
         * replaces the filter. messages already queued stay, also those the new
         * filter would not let through - RestrictFilter() removes them as well.
         * takes the bus lock, as RestrictFilter() and Send() do, so a Send()
         * sees the old filter or the new one; like Send(), call it from a task,
         * not from the constructor of a global object: the bus is a static
         * member of the template and may not be constructed yet.
         */
        void SetFilter( uint64_t filter )
        {
            _lock.Lock();
            {
                _filter = filter;
            }
            _lock.Unlock();
        }

        /*
         * adds the bits of filter to the filter: more ids get through. under the
         * bus lock, as SetFilter().
         */
        void AddFilter( uint64_t filter )
        {
            _lock.Lock();
            {
                _filter |= filter;
            }
            _lock.Unlock();
        }

        /*
         * clears the bits of filter in the filter: fewer ids get through; messages
         * already queued stay. under the bus lock, as SetFilter().
         */
        void RemoveFilter( uint64_t filter )
        {
            _lock.Lock();
            {
                _filter &= (uint64_t) ~filter;
            }
            _lock.Unlock();
        }

        /*
         * set the filter - one or a combination of filters - and remove every
         * queued message the new filter would not let through, judged by the same
         * rule Send() applies. both happen under _lock, which Send() holds while it
         * checks the filters, so no message can slip past the new filter meanwhile.
         * messages put in front by Echo() bypass the filter when they are queued,
         * but are judged here like all others. like SetFilter(), call it from a
         * task, not from the constructor of a global object.
         */
        void RestrictFilter( uint64_t filter )
        {
            _lock.Lock();
            {
                _filter = filter;

                if( _q != nullptr )
                {
                    coremsg_t<T> msg;

                    uint32_t handle = _q->EnterCriticalSection();
                    {

                        for( uint32_t i = _q->Count(); i != 0; --i )
                        {
                            _q->Receive( msg, mT::timeout::NONE );

                            if( ( msg.id & filter ) == msg.id )
                            {
                                _q->Send( std::move( msg ), mT::timeout::NONE );
                            }

                        }

                    }
                    _q->LeaveCriticalSection( handle );
                }

            }
            _lock.Unlock();
        }

        /*
         * makes the participant listen: it gets a queue of qsize messages and
         * joins the bus, and from now on every Send() delivers to it what its
         * filter lets through. true when it joined; false when it listens
         * already - nothing changes then. the queue comes from the heap through
         * new; running out of it is not reported. takes the bus lock. call it
         * from a task, not from the constructor of a global object: the bus is a
         * static member of the template and may not be constructed yet.
         */
        bool EnableListen( size_t qsize = 4 )
        {
            bool success;

            if( success = ( _q == nullptr ); success )
            {
                _q = new mP::queue<coremsg_t<T>>( qsize );
                join( this );
            }

            return( success );
        }

        /*
         * leaves the bus and destroys the queue with every message in it; nothing
         * happens when the participant does not listen. takes the bus lock, so a
         * Send() that walks the bus in another task finishes first. no task may
         * wait in Listen() on this participant meanwhile.
         */
        void DisableListen()
        {

            if( _q != nullptr )
            {
                leave( this );
                delete _q; _q = nullptr;
            }

        }

        /*
         * puts a copy of msg into the queue of every listening participant whose
         * filter holds all bits of msg.id - ( msg.id & filter ) == msg.id - so
         * id 0 reaches every one of them. the sender itself gets it only with
         * echo true, and only when it listens and its filter lets msg through.
         * never waits for room: a full queue loses the message without a word.
         * takes the bus lock while it walks the participants. call it from a
         * task, not from the constructor of a global object: the bus is a static
         * member of the template and may not be constructed yet.
         */
        void Send( const coremsg_t<T>& msg, bool echo = false ) const
        {
            _lock.Lock();
            {

                for( corenet<ID, T> *node_p = _nodeList.GetHead(); node_p != nullptr; node_p = _nodeList.GetNext( node_p ) )
                {

                    if( ( echo || ( node_p != this ) ) && ( ( msg.id & node_p->_filter ) == msg.id ) )
                    {
                        (node_p->_q)->Send( msg, mT::timeout::NONE );
                    }

                }

            }
            _lock.Unlock();
        }

        /*
         * as Send( coremsg_t<T>( id, payload ), echo ).
         */
        void Send( uint64_t id, const T& payload, bool echo = false ) const
        {
            coremsg_t<T> msg( id, payload );
            Send( msg, echo );
        }

        /*
         * as Send( id, payload, echo ); the payload is copied all the same, since
         * coremsg_t takes it by const reference.
         */
        void Send( uint64_t id, T&& payload, bool echo = false ) const
        {
            coremsg_t<T> msg( id, std::move( payload ) );
            Send( msg, echo );
        }

        /*
         * as Send( id, *payload_p, echo ).
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        void Send( uint64_t id, const U *payload_p, bool echo = false ) const
        {
            coremsg_t<T> msg( id, *payload_p );
            Send( msg, echo );
        }

        /*
         * puts msg in front of this participant's own queue, past the filter and
         * without the bus: it is received next, before everything that waits
         * there - of two echoes the newer first. never waits: with the queue
         * full the message is lost without a word. nothing happens when the
         * participant does not listen.
         */
        template<typename Q>
        void Echo( Q&& msg ) const
        {

            if( _q != nullptr )
            {
                _q->SendToFront( std::forward<Q>( msg ), mT::timeout::NONE );
            }
            
        }

        /*
         * as Echo( coremsg_t<T>( id, payload ) ).
         */
        void Echo( uint64_t id, const T& payload ) const
        {
            coremsg_t<T> msg( id, payload );
            Echo( std::move( msg ) );
        }

        /*
         * as Echo( id, payload ); the payload is copied all the same, as in Send().
         */
        void Echo( uint64_t id, T&& payload ) const
        {
            coremsg_t<T> msg( id, std::move( payload ) );
            Echo( std::move( msg ) );
        }

        /*
         * as Echo( id, *payload_p ).
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        void Echo( uint64_t id, const U *payload_p ) const
        {
            coremsg_t<T> msg( id, *payload_p );
            Echo( std::move( msg ) );
        }

        /*
         * takes the next message of the participant's queue - the oldest, unless
         * an echo stands in front of it - into msg. waits while the queue is
         * empty; returns at once if it holds one. msg is changed only with OK.
         *   OK       msg holds the message
         *   TIMEOUT  nothing came within timeout ticks; with timeout NONE at once
         *            if the queue is empty
         *   ABORT    at once when the participant does not listen, or the waiting
         *            task was aborted
         */
        mT::result Listen( coremsg_t<T>& msg, uint32_t timeout = mT::timeout::INFINITE )
        {

            if( _q == nullptr )
            {
                return( mT::result::ABORT );
            }

            return( _q->Receive( msg, timeout ) );
        }

        /*
         * as Listen( msg, timeout ), into id and payload; both are changed only
         * with OK.
         */
        mT::result Listen( uint64_t& id, T& payload, uint32_t timeout = mT::timeout::INFINITE )
        {
            /*
             * payload starts as T(), so that a T without a constructor holds a
             * value as well
             */
            coremsg_t<T> msg( coremsg_t<T>::INVALID, T() );
            mT::result   result;

            if( result = Listen( msg, timeout ); result == mT::result::OK )
            {
                id      = std::move( msg.id );
                payload = std::move( msg.payload );
            }

            return( result );
        }

        /*
         * true when the participant listens and a message waits in its queue.
         */
        bool HasMessage() const
        {
            
            if( _q != nullptr )
            {
                return( _q->Count() != 0 );
            }
            
            return( false );
        }

        /*
         * how many messages wait in the queue; 0 when the participant does not
         * listen.
         */
        size_t MessageCount() const
        {
            
            if( _q != nullptr )
            {
                return( _q->Count() );
            }
            
            return( 0 );
        }

        /*
         * destroys every message in the queue; nothing happens when the
         * participant does not listen.
         */
        void Purge() const
        {
            
            if( _q != nullptr )
            {
                _q->Purge();
            }
            
        }

        /*
         * removes every queued message whose id equals id - equal, not the routing
         * rule; the others keep their order. nothing happens when the participant
         * does not listen.
         */
        void RemoveMessage( uint64_t id ) const
        {
            
            if( _q == nullptr )
            {
                return;
            }
            
            coremsg_t<T> msg;

            uint32_t handle = _q->EnterCriticalSection();
            {

                for( uint32_t i = _q->Count(); i != 0; --i )
                {
                    _q->Receive( msg, mT::timeout::NONE );

                    if( msg.id != id )
                    {
                        _q->Send( std::move( msg ), mT::timeout::NONE );
                    }

                }

            }
            _q->LeaveCriticalSection( handle );

        }

    private:
        uint64_t                 _filter;
        mP::queue<coremsg_t<T>> *_q;

    private:
        static ::dll::list<corenet<ID,T>> _nodeList;
        static mP::lock                   _lock;

    private:
        void join( corenet<ID,T> *node_p )
        {
            _lock.Lock();
            {
                _nodeList.AddTail( node_p );
            }
            _lock.Unlock();
        }

        void leave( corenet<ID,T> *node_p )
        {
            _lock.Lock();
            {
                node_p->Remove();
            }
            _lock.Unlock();
        }

};

/**
 * class inline functions/variables
 *******************************************************************************
 */
template<uint32_t ID, typename T>
inline ::dll::list<corenet<ID, T>> corenet<ID, T>::_nodeList;

template<uint32_t ID, typename T>
inline mP::lock                    corenet<ID, T>::_lock;

/**
 * namespace end
 *******************************************************************************
 */
};  // namespace mA
};  // namespace microPlasma

#endif

