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
 * microplasma queue link
 *
 ******************************************************************************/
#ifndef __mA_qlink_HPP__
#define __mA_qlink_HPP__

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
 * single linked queue
 ***********************************************************************
 */
/*
 * qlink - one mP::queue<T> for the whole program, named by its type
 *
 * every instance of qlink<ID, T>, in any file, is a handle to the same queue:
 * the first instance creates it with new, the last one deletes it, both under
 * the scheduler lock. ID and T together name the queue - qlink<1, int> and
 * qlink<1, float> are two queues - so keep every ID in one enum. the calls
 * forward to the queue. a task that sends can receive its own message: for
 * two endpoints take q2link.
 */
template<uint32_t ID, class T>
class qlink final
{
    public:
        /*
         * deleted: a qlink is made with its size - qlink<ID, T> q; does not
         * compile.
         */
        qlink() = delete;

        /*
         * every instance is counted and the last one deletes the queue. a copy
         * would not be counted, but its destructor would count down
         */
        qlink( const qlink& ) = delete;
        qlink& operator = ( const qlink& ) = delete;

        /*
         * joins the queue of qlink<ID, T>. the first instance creates it for size
         * items; for every later one size does not count. the queue lives until
         * the last instance is destroyed, and goes with what it holds.
         */
        qlink( size_t size )
        {
            LockScheduler()
            {

                if( _instance++ == 0 )
                {
                    _q = new mP::queue<T>( size );
                }

            }
            UnlockScheduler();
        }

        ~qlink()
        {
            LockScheduler()
            {

                if( --_instance == 0 )
                {
                    delete _q;
                }

            }
            UnlockScheduler();
        }

        /*
         * as mP::queue::Send( msg, timeout ) of the shared queue: appends msg,
         * waits while the queue is full; OK, TIMEOUT, ABORT or DELETED.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        mT::result Send( Q&& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _q->Send( std::forward<Q>( msg ), timeout ) );
        }

        /*
         * as Send( *msg_p, timeout ).
         */
        mT::result Send( const T *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _q->Send( msg_p, timeout ) );
        }

        /*
         * as mP::queue::SendBulk( msg, n, timeout ) of the shared queue: all n or
         * none, waits until all fit; OK, TIMEOUT, ABORT, DELETED, or INVALID when
         * n is above the size of the queue.
         */
        mT::result SendBulk( const T msg[], size_t n, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _q->SendBulk( msg, n, timeout ) );
        }

        /*
         * as mP::queue::Overwrite( msg ) of the shared queue: never waits, and in
         * a full queue msg replaces the oldest item; returns OK.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        mT::result Overwrite( Q&& msg )
        {
            return( _q->Overwrite( std::forward<Q>( msg ) ) );
        }

        /*
         * as Overwrite( *msg_p ).
         */
        mT::result Overwrite( const T *msg_p )
        {
            return( _q->Overwrite( msg_p ) );
        }

        /*
         * as mP::queue::OverwriteBulk( msg, n ) of the shared queue: never waits;
         * OK, or INVALID when n is above the size of the queue.
         */
        mT::result OverwriteBulk( const T msg[], size_t n )
        {
            return( _q->OverwriteBulk( msg, n ) );
        }

        /*
         * as mP::queue::Receive( msg, timeout ) of the shared queue: takes the
         * oldest item, waits while the queue is empty; OK, TIMEOUT, ABORT or
         * DELETED.
         */
        mT::result Receive( T& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _q->Receive( msg, timeout ) );
        }

        /*
         * as Receive( *msg_p, timeout ).
         */
        mT::result Receive( T *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _q->Receive( msg_p, timeout ) );
        }

        /*
         * as mP::queue::ReceiveBulk( msg, n, received, timeout ) of the shared
         * queue: waits until n items are there, takes what is there when the
         * timeout runs out; OK, TIMEOUT with received telling how many, ABORT or
         * DELETED.
         */
        mT::result ReceiveBulk( T msg[], size_t n, size_t& received, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _q->ReceiveBulk( msg, n, received, timeout ) );
        }

        /*
         * as mP::queue::Purge() of the shared queue: destroys every item in it -
         * for every instance - and resumes the tasks waiting in Send...().
         */
        void Purge()
        {
            _q->Purge();
        }

    private:
        static uint32_t      _instance;
        static mP::queue<T> *_q;
};

/*
 * double linked queue
 ***********************************************************************
 */
/*
 * q2link - two queues crosswise for exactly two endpoints, named by its type
 *
 * the pair has two ends: the first receives from the first queue and sends
 * into the second, the second end the other way round - what one sends, the
 * other receives. an instance of q2link<ID, T> takes an end that is free and
 * holds it until it is destroyed: when the first instance goes and a new one
 * comes while the second still exists, the new one takes the first end. the
 * instance that finds both ends free creates both queues with new, and they
 * go when both ends are free again. a third instance at the same time gets
 * no end - its queues are nullptr, and using it is an error.
 *
 * NOTE
 * Send() and Overwrite() with a pointer are templates that take only a pointer
 * to T or to a class derived from T. so a number - 0 too, which would also be
 * a null pointer constant - goes to the form with const T&: on a
 * q2link<ID, uint32_t>, Send( 0 ) sends a 0
 */
template<uint32_t ID, class T>
class q2link final
{
    public:
        /*
         * deleted: a q2link is made with its size - q2link<ID, T> q; does not
         * compile.
         */
        q2link() = delete;

        /*
         * every instance holds an end of the pair and frees it in its
         * destructor. a copy would hold the same end without having taken it,
         * and its destructor would free the end the original still holds
         */
        q2link( const q2link& ) = delete;
        q2link& operator = ( const q2link& ) = delete;

        /*
         * joins the pair of q2link<ID, T> at an end that is free. with both ends
         * free it creates both queues, each for size items - otherwise size does
         * not count.
         */
        q2link( size_t size )
        {
            LockScheduler()
            {

                if( !_taken[0] && !_taken[1] )
                {
                    _q[0] = new mP::queue<T>( size );
                    _q[1] = new mP::queue<T>( size );
                }

                if( !_taken[0] )
                {
                    _taken[0] = true;

                    _rcvQ = _q[0];
                    _xmtQ = _q[1];
                }
                else if( !_taken[1] )
                {
                    _taken[1] = true;

                    _rcvQ = _q[1];
                    _xmtQ = _q[0];
                }
                else
                {   // no more than 2 instances are allowed
                    _rcvQ = nullptr;
                    _xmtQ = nullptr;
                }

            }
            UnlockScheduler();
        }

        /*
         * frees its end; when both ends are free, both queues go with what they
         * hold. an instance without an end frees nothing.
         */
        ~q2link()
        {
            LockScheduler()
            {

                if( _rcvQ != nullptr )
                {
                    _taken[( _rcvQ == _q[0] ) ? 0 : 1] = false;

                    if( !_taken[0] && !_taken[1] )
                    {
                        delete _q[0];
                        delete _q[1];

                        _q[0] = nullptr;
                        _q[1] = nullptr;
                    }

                }

            }
            UnlockScheduler();
        }

        /*
         * as mP::queue::Send( msg, timeout ) of the queue this end sends into:
         * waits while it is full; OK, TIMEOUT, ABORT or DELETED.
         */
        mT::result Send( const T& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _xmtQ->Send( msg, timeout ) );
        }

        /*
         * as Send( *msg_p, timeout ).
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        mT::result Send( const U *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _xmtQ->Send( msg_p, timeout ) );
        }

        /*
         * as mP::queue::SendBulk( msg, n, timeout ) of the queue this end sends
         * into: all n or none; OK, TIMEOUT, ABORT, DELETED, or INVALID when n is
         * above its size.
         */
        mT::result SendBulk( const T msg[], size_t n, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _xmtQ->SendBulk( msg, n, timeout ) );
        }

        /*
         * as mP::queue::Overwrite( msg ) of the queue this end sends into: never
         * waits, and in a full queue msg replaces the oldest item; returns OK.
         */
        mT::result Overwrite( const T& msg )
        {
            return( _xmtQ->Overwrite( msg ) );
        }

        /*
         * as Overwrite( *msg_p ).
         */
        template<typename U, typename std::enable_if<std::is_convertible<const U *, const T *>::value, void>::type* = nullptr>
        mT::result Overwrite( const U *msg_p )
        {
            return( _xmtQ->Overwrite( msg_p ) );
        }

        /*
         * as mP::queue::OverwriteBulk( msg, n ) of the queue this end sends into:
         * never waits; OK, or INVALID when n is above its size.
         */
        mT::result OverwriteBulk( const T msg[], size_t n )
        {
            return( _xmtQ->OverwriteBulk( msg, n ) );
        }

        /*
         * as mP::queue::Receive( msg, timeout ) of the queue this end receives
         * from: takes the oldest item the other end sent, waits while there is
         * none; OK, TIMEOUT, ABORT or DELETED.
         */
        mT::result Receive( T& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _rcvQ->Receive( msg, timeout ) );
        }

        /*
         * as Receive( *msg_p, timeout ).
         */
        mT::result Receive( T *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _rcvQ->Receive( msg_p, timeout ) );
        }

        /*
         * as mP::queue::ReceiveBulk( msg, n, received, timeout ) of the queue this
         * end receives from; OK, TIMEOUT with received telling how many, ABORT or
         * DELETED.
         */
        mT::result ReceiveBulk( T msg[], size_t n, size_t& received, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _rcvQ->ReceiveBulk( msg, n, received, timeout ) );
        }

        /*
         * as mP::queue::Purge() of the queue this end receives from: destroys what
         * the other end sent and this end has not taken, and resumes the other
         * end when it waits in Send...().
         */
        void Purge()
        {
            _rcvQ->Purge();
        }

    private:
        mP::queue<T> *_rcvQ;
        mP::queue<T> *_xmtQ;

    private:
        static bool          _taken[2];         // end 0 receives from _q[0], end 1 from _q[1]
        static mP::queue<T> *_q[2];
};

/**
 * class inline functions/variables
 *******************************************************************************
 */

/*
 * single linked queue variables
 */
template<uint32_t ID, class T>
inline uint32_t      qlink<ID,T>::_instance = 0;

template<uint32_t ID, class T>
inline mP::queue<T> *qlink<ID,T>::_q        = nullptr;

/*
 * double linked queue variables
 */
template<uint32_t ID, class T>
inline bool          q2link<ID,T>::_taken[2] = { false, false };

template<uint32_t ID, class T>
inline mP::queue<T> *q2link<ID,T>::_q[2]     = { nullptr, nullptr };

/**
 * namespace end
 *******************************************************************************
 */
};  // namespace mA
};  // namespace microPlasma

#endif

