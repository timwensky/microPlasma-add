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
 * microPlasma add-on: mA::dispatcher (event-)
 *
 ******************************************************************************/
#ifndef __mA_dispatcher_HPP__
#define __mA_dispatcher_HPP__

/**
 * include files
 *******************************************************************************
 */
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
 * dispatcher - one publisher, any number of callbacks, called at once
 *
 * operator += subscribes a delegate and returns its handler, -= takes that
 * handler out again, and operator () calls every delegate with the arguments
 * given, in the order they subscribed, on the calling task and its stack: no
 * queue, and no task switch but the wait for the lock while another task
 * holds it - calling the delegates, say. Args... are the parameter types of
 * the delegates. the handlers come from the global operator new.
 *
 * the calls that change or walk the subscriptions take the lock of the
 * dispatcher, an mP::mutexslim - recursive, without priority inheritance -
 * and wait for it without a timeout until they hold it: a wait that ends
 * with ABORT is repeated. an Abort() that meets the task while it waits for
 * the lock is kept: once the task holds the lock, its next wait returns
 * ABORT, as if the abort had come only then. a Resume() that meets it there
 * is lost. the delegates are called outside the wait for the lock: a
 * delegate that waits meets an abort as usual.
 */
template<class... Args>
class dispatcher
{
    public:
        /*
         * one subscription: the delegate and the node that links it into the
         * dispatcher. operator += makes it, operator -= and Purge() delete it.
         * its destructor takes it out of the list it is in, without the lock of
         * the dispatcher: delete a handler through -= only.
         */
        class handler: public ::dll::node<handler>
        {
            public:
                std::function<void (Args...)> delegate;

            public:
                ~handler()
                {
                    ::dll::node<handler>::Remove();
                }

            friend class dispatcher;
        };

    public:
        /*
         * creates a dispatcher without subscriptions.
         */
        dispatcher()
        {
        }

        /*
         * subscribes a copy of every delegate of other, in its order: new
         * handlers, not those of other. takes the lock of other, then its own -
         * never both at once.
         */
        dispatcher( const dispatcher& other )
        {
            copy( other );
        }

        /*
         * takes over the handlers of other, which has none then: what += of other
         * returned unsubscribes from this one now. no lock is taken.
         */
        dispatcher( dispatcher&& other )
        {
            claim( other );
        }

        /*
         * replaces the subscriptions with copies of those of other, as the copy
         * constructor does; the old handlers are deleted. a dispatcher assigned
         * to itself stays as it is.
         */
        const dispatcher& operator = ( const dispatcher& other )
        {

            if( this != &other )
            {
                copy( other );
            }

            return( *this );
        }

        /*
         * deletes the handlers of this dispatcher and takes over those of other,
         * under its own lock only. a dispatcher assigned to itself stays as it is.
         */
        const dispatcher& operator = ( dispatcher&& other )
        {

            if( this != &other )
            {
                retain( _mutex );
                {
                    Purge();
                    claim( other );
                }
                _mutex.Release();
            }

            return( *this );
        }

        ~dispatcher()
        {
            Purge();
        }

        /*
         * subscribes delegate: a new handler, from the global operator new, goes
         * to the end - it is called after every one subscribed before it. the
         * memory for it must be there.
         *
         * the dispatcher owns the returned handler. keep the pointer if you
         * intend to unsubscribe later via operator -=. otherwise the handler
         * lives until the dispatcher is destroyed or Purge() is called.
         */
        handler *operator += ( const std::function<void (Args...)>& delegate )
        {
            handler *handler_p = new handler;
            handler_p->delegate = delegate;

            retain( _mutex );
            {
                _handlers.AddTail( handler_p );
            }
            _mutex.Release();

            return( handler_p );
        }

        /*
         * unsubscribes handler_p and deletes it.
         *
         * the handler must have been obtained from this dispatcher's +=
         * operator and still be subscribed: it is taken out of whatever list it
         * is in, without a check. after this call the pointer is invalid.
         */
        void operator -= ( handler *handler_p )
        {
            retain( _mutex );
            {
                handler_p->Remove();
                delete handler_p;
            }
            _mutex.Release();

        }

        /*
         * calls every delegate with args, in the order they subscribed, one after
         * the other on the calling task, and returns when the last one has. holds
         * the lock of the dispatcher for the whole round: a delegate that waits
         * keeps every other task out of the dispatcher that long.
         *
         * IMPORTANT: handlers must NOT modify this dispatcher during dispatch.
         * adding or removing handlers from within a delegate corrupts the
         * iteration -- the intrusive list does not support modify-while-iterate.
         * the recursive mutex would technically allow re-entry, but the list
         * traversal makes no guarantees in that case.
         */
        void operator () ( Args... args )
        {
            retain( _mutex );
            {

                for( handler *handler_p = _handlers.GetHead(); handler_p != nullptr; handler_p = _handlers.GetNext( handler_p ) )
                {
                    handler_p->delegate( args... );
                }

            }
            _mutex.Release();
        }

        /*
         * unsubscribes and deletes every handler; the pointers += returned are
         * invalid then.
         */
        void Purge()
        {
            retain( _mutex );
            {

                while( !_handlers.IsEmpty() )
                {
                    operator -= ( _handlers.GetHead() );
                }

            }
            _mutex.Release();
        }

        /*
         * true when no delegate is subscribed; read without the lock.
         */
        bool IsEmpty() const
        {
            return( _handlers.IsEmpty() );
        }

        /*
         * true when a delegate is subscribed, as !IsEmpty().
         *
         * explicit: without it the integral promotion that follows makes
         * d1 == d2, d + 1, int n = d and switch( d ) compile silently.
         * if( d ) and !d still work - those are contextual conversions
         */
        explicit operator bool() const
        {
            return( !_handlers.IsEmpty() );
        }

    protected:
        ::dll::list<handler>  _handlers;
        mutable mP::mutexslim _mutex;

    protected:
        /*
         * replaces the subscriptions with copies of the delegates of other.
         *
         * NOTE
         * deliberately done in two phases so that the source lock and the
         * target lock are never held at the same time. holding both would
         * fix the order to this-then-other, and two tasks running a = b and
         * b = a would deadlock each other for good (the default timeout is
         * INFINITE). the replacement still happens inside ONE critical
         * section, so nobody ever observes a half filled dispatcher.
         */
        void copy( const dispatcher& other )
        {
            ::dll::list<handler> copied;

            /*
             * phase 1: snapshot the source, holding the SOURCE lock only
             */
            retain( other._mutex );
            {

                for( handler *handler_p = other._handlers.GetHead(); handler_p != nullptr; handler_p = other._handlers.GetNext( handler_p ) )
                {
                    handler *copy_p  = new handler;
                    copy_p->delegate = handler_p->delegate;

                    copied.AddTail( copy_p );
                }

            }
            other._mutex.Release();

            /*
             * phase 2: replace the content, holding the TARGET lock only
             */
            retain( _mutex );
            {
                Purge();

                for( handler *handler_p = copied.RemoveHead(); handler_p != nullptr; handler_p = copied.RemoveHead() )
                {
                    _handlers.AddTail( handler_p );
                }

            }
            _mutex.Release();
        }

        /*
         * moves every handler of other to the end of this dispatcher, without a
         * lock.
         */
        void claim( dispatcher& other )
        {

            for( handler *handler_p = other._handlers.RemoveHead(); handler_p != nullptr; handler_p = other._handlers.RemoveHead() )
            {
                _handlers.AddTail( handler_p );
            }

        }

    private:
        /*
         * takes mutex for the calling task; a wait that ends without it, with
         * ABORT or DELETED, is repeated. the waits stand between
         * mP::task::DeferAbort() and RestoreAbort().
         */
        static void retain( mP::mutexslim& mutex )
        {
            bool deferred = mP::task::DeferAbort();

            while( mutex.Retain() != mT::result::OK )
            {   // the wait ended without the mutex
            }

            mP::task::RestoreAbort( deferred );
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

