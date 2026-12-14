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
 * microplasma mailbox link
 *
 ******************************************************************************/
#ifndef __mA_mbxlink_HPP__
#define __mA_mbxlink_HPP__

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
 * single linked mailbox
 ***********************************************************************
 */
/*
 * mbxlink - one mP::mailbox<T> for the whole program, named by its type
 *
 * every instance of mbxlink<ID, T>, in any file, is a handle to the same
 * mailbox, a single slot: the first instance creates it with new, the last
 * one deletes it, both under the scheduler lock. ID and T together name it.
 * the calls forward to the mailbox. Send() waits while the slot is full and
 * Overwrite() replaces what it holds: the latest value wins with Overwrite()
 * only.
 */
template<uint32_t ID, class T>
class mbxlink final
{
    public:
        /*
         * every instance is counted and the last one deletes the mailbox. a
         * copy would not be counted, but its destructor would count down
         */
        mbxlink( const mbxlink& ) = delete;
        mbxlink& operator = ( const mbxlink& ) = delete;

        /*
         * joins the mailbox of mbxlink<ID, T>; the first instance creates it. it
         * lives until the last instance is destroyed, and goes with its content.
         */
        mbxlink()
        {
            LockScheduler()
            {

                if( _instance++ == 0 )
                {
                    _mbx = new mP::mailbox<T>;
                }

            }
            UnlockScheduler();
        }

        ~mbxlink()
        {
            LockScheduler()
            {

                if( --_instance == 0 )
                {
                    delete _mbx;
                }

            }
            UnlockScheduler();
        }

        /*
         * as Send( *msg_p, timeout ).
         */
        mT::result Send( const T *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _mbx->Send( msg_p, timeout ) );
        }

        /*
         * as mP::mailbox::Send( msg, timeout ) of the shared mailbox: puts msg into
         * the slot, waits while it is full; OK, TIMEOUT, ABORT or DELETED.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        mT::result Send( Q&& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _mbx->Send( std::forward<Q>( msg ), timeout ) );
        }

        /*
         * as Overwrite( *msg_p ).
         */
        mT::result Overwrite( const T *msg_p )
        {
            return( _mbx->Overwrite( msg_p ) );
        }

        /*
         * as mP::mailbox::Overwrite( msg ) of the shared mailbox: puts msg into the
         * slot, full or not, and never waits; returns OK.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        mT::result Overwrite( Q&& msg )
        {
            return( _mbx->Overwrite( std::forward<Q>( msg ) ) );
        }

        /*
         * as mP::mailbox::Receive( msg, timeout ) of the shared mailbox: takes the
         * content and empties the slot, waits while it is empty; OK, TIMEOUT,
         * ABORT or DELETED.
         */
        mT::result Receive( T& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _mbx->Receive( msg, timeout ) );
        }

        /*
         * as Receive( *msg_p, timeout ).
         */
        mT::result Receive( T *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _mbx->Receive( msg_p, timeout ) );
        }

        /*
         * as mP::mailbox::Purge() of the shared mailbox: destroys the content, if
         * any, and resumes the most urgent task waiting in Send().
         */
        void Purge()
        {
            _mbx->Purge();
        }

    private:
        static uint32_t        _instance;
        static mP::mailbox<T> *_mbx;
};

/*
 * double linked mailbox
 ***********************************************************************
 */
/*
 * mbx2link - two mailboxes crosswise for exactly two endpoints, named by its
 * type
 *
 * as q2link, on two mailboxes: the first end receives from the first mailbox
 * and sends into the second, the second end the other way round. an instance
 * of mbx2link<ID, T> takes an end that is free and holds it until it is
 * destroyed: when the first instance goes and a new one comes while the
 * second still exists, the new one takes the first end. the instance that
 * finds both ends free creates both mailboxes with new, and they go when both
 * ends are free again. a third instance at the same time gets no end - its
 * mailboxes are nullptr, and using it is an error.
 */
template<uint32_t ID, class T>
class mbx2link final
{
    public:
        /*
         * every instance holds an end of the pair and frees it in its
         * destructor. a copy would hold the same end without having taken it,
         * and its destructor would free the end the original still holds
         */
        mbx2link( const mbx2link& ) = delete;
        mbx2link& operator = ( const mbx2link& ) = delete;

        /*
         * joins the pair of mbx2link<ID, T> at an end that is free; with both
         * ends free it creates both mailboxes.
         */
        mbx2link()
        {
            LockScheduler()
            {

                if( !_taken[0] && !_taken[1] )
                {
                    _mbx[0] = new mP::mailbox<T>;
                    _mbx[1] = new mP::mailbox<T>;
                }

                if( !_taken[0] )
                {
                    _taken[0] = true;

                    _rcvMbx = _mbx[0];
                    _xmtMbx = _mbx[1];
                }
                else if( !_taken[1] )
                {
                    _taken[1] = true;

                    _rcvMbx = _mbx[1];
                    _xmtMbx = _mbx[0];
                }
                else
                {   // no more than 2 instances are allowed
                    _rcvMbx = nullptr;
                    _xmtMbx = nullptr;
                }

            }
            UnlockScheduler();
        }

        /*
         * frees its end; when both ends are free, both mailboxes go with what
         * they hold. an instance without an end frees nothing.
         */
        ~mbx2link()
        {
            LockScheduler()
            {

                if( _rcvMbx != nullptr )
                {
                    _taken[( _rcvMbx == _mbx[0] ) ? 0 : 1] = false;

                    if( !_taken[0] && !_taken[1] )
                    {
                        delete _mbx[0];
                        delete _mbx[1];

                        _mbx[0] = nullptr;
                        _mbx[1] = nullptr;
                    }

                }

            }
            UnlockScheduler();
        }

        /*
         * as Send( *msg_p, timeout ).
         */
        mT::result Send( const T *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _xmtMbx->Send( msg_p, timeout ) );
        }

        /*
         * as mP::mailbox::Send( msg, timeout ) of the mailbox this end sends into:
         * waits while its slot is full; OK, TIMEOUT, ABORT or DELETED.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        mT::result Send( Q&& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _xmtMbx->Send( std::forward<Q>( msg ), timeout ) );
        }

        /*
         * as Overwrite( *msg_p ).
         */
        mT::result Overwrite( const T *msg_p )
        {
            return( _xmtMbx->Overwrite( msg_p ) );
        }

        /*
         * as mP::mailbox::Overwrite( msg ) of the mailbox this end sends into:
         * replaces its content, full or not, and never waits; returns OK.
         */
        template<typename Q, typename std::enable_if<std::is_convertible<Q, T>::value, void>::type* = nullptr>
        mT::result Overwrite( Q&& msg )
        {
            return( _xmtMbx->Overwrite( std::forward<Q>( msg ) ) );
        }

        /*
         * as mP::mailbox::Receive( msg, timeout ) of the mailbox this end receives
         * from: takes what the other end put in, waits while it is empty; OK,
         * TIMEOUT, ABORT or DELETED.
         */
        mT::result Receive( T& msg, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _rcvMbx->Receive( msg, timeout ) );
        }

        /*
         * as Receive( *msg_p, timeout ).
         */
        mT::result Receive( T *msg_p, uint32_t timeout = mT::timeout::INFINITE )
        {
            return( _rcvMbx->Receive( msg_p, timeout ) );
        }

        /*
         * as mP::mailbox::Purge() of the mailbox this end receives from: destroys
         * what the other end left in it and resumes the other end when it waits
         * in Send().
         */
        void Purge()
        {
            _rcvMbx->Purge();
        }

    private:
        mP::mailbox<T> *_rcvMbx;
        mP::mailbox<T> *_xmtMbx;

    private:
        static bool            _taken[2];       // end 0 receives from _mbx[0], end 1 from _mbx[1]
        static mP::mailbox<T> *_mbx[2];
};

/**
 * class inline functions/variables
 *******************************************************************************
 */

/*
 * single linked mailbox variables
 */
template<uint32_t ID, class T>
inline uint32_t        mbxlink<ID,T>::_instance = 0;

template<uint32_t ID, class T>
inline mP::mailbox<T> *mbxlink<ID,T>::_mbx      = nullptr;

/*
 * double linked mailbox variables
 */
template<uint32_t ID, class T>
inline bool            mbx2link<ID,T>::_taken[2] = { false, false };

template<uint32_t ID, class T>
inline mP::mailbox<T> *mbx2link<ID,T>::_mbx[2]   = { nullptr, nullptr };

/**
 * namespace end
 *******************************************************************************
 */
};  // namespace mA
};  // namespace microPlasma

#endif

