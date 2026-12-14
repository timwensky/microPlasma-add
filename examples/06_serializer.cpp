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
 * EXAMPLE 06: mA::ISerializable - a record that describes itself, by hand
 *******************************************************************************
 *
 * what it is:
 *   a type derives from mA::ISerializable and lists its members in
 *   serialize() and deserialize(). mA::serializer<> is a buffer in RAM: <<
 *   writes a whole record into it, >> reads one back, ToArray() and
 *   FromArray() move the bytes to and from a transport. << and >> know
 *   numbers, std::string, the standard containers, the containers of this
 *   library and every ISerializable - a member that describes itself is
 *   written by naming it
 *
 * when to use it:
 *   to store an object and get it back - in a file, in flash - or to send it
 *   over a link. stored data outlives the firmware that wrote it: the record
 *   starts with its version, and deserialize() reads an older layout as well.
 *   a class that only lists its members can leave the two functions to the
 *   macros of example 07
 *
 * what it shows:
 *   - a record with a member that describes itself and a list of this
 *     library: << names them, each one writes itself
 *   - ToArray() takes every byte out, FromArray() puts them in on the other
 *     side
 *   - a record of firmware 1 is read; what version 2 added keeps its defaults
 *   - a record that ends early: what came is read, every member past the end
 *     keeps its value
 *
 * what to watch:
 *   - there are no type tags and no length of the record: the format is the
 *     static type at the call site. s << 5 writes four bytes because 5 is an
 *     int. both ends must agree on every type, in order
 *   - reading past the end says nothing: a member past the end keeps its
 *     value. read a length of your own with ReadRaw() and use it only when
 *     all four bytes came
 *   - ToArray() consumes, FromArray() appends
 *   - the overrides of serialize() and deserialize() must be public
 *   - a plain struct is written as an image of its memory, padding included.
 *     a pointer is refused when compiling. a C string - a char array, too -
 *     goes out as its length and its characters, but >> cannot read it back:
 *     use std::string
 *   - the version as static constexpr: a static const without a definition
 *     does not link, since << takes it by reference
 *
 * manual: user manual, Part VI, §6.8
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_list.hpp"
#include "mA_serializer.hpp"
#include <string>
#include <vector>

using namespace microPlasma;

/*
 * a part of the record that describes itself: whoever holds one writes it by
 * naming it
 */
class calibration_t: public mA::ISerializable
{
    public:
        int32_t  offset = 0;
        uint32_t gain   = 1000;

        void serialize( mA::ISerializer& s ) const override
        {
            s << offset << gain;
        }

        void deserialize( mA::ISerializer& s ) override
        {
            s >> offset >> gain;
        }

};

/*
 * the record of a station. firmware 1 stored name and interval; version 2
 * added the calibration and the limits
 */
class station_t: public mA::ISerializable
{
    public:
        static constexpr uint32_t VERSION = 2;

        std::string             name;
        uint32_t                interval = 100;
        calibration_t           calibration;
        mA::dll::list<uint32_t> limits;

        void serialize( mA::ISerializer& s ) const override
        {
            s << VERSION << name << interval << calibration << limits;
        }

        void deserialize( mA::ISerializer& s ) override
        {
            uint32_t version = 0;                   // stays 0 when nothing is stored

            if( s >> version; version == VERSION )
            {
                s >> name >> interval >> calibration >> limits;
            }
            else if( version == 1 )                 // the layout of firmware 1
            {
                s >> name >> interval;
            }

        }

};

mP::task demo( []( mP::task *, void * )
{
    station_t north;

    north.name               = "north";
    north.interval           = 250;
    north.calibration.offset = -12;
    north.calibration.gain   = 1020;
    north.limits.AddTail( 10u );
    north.limits.AddTail( 20u );
    north.limits.AddTail( 30u );

    /*
     * into the buffer and back
     */
    mA::serializer<> s;
    station_t        back;

    s << north;                                     // the station's own serialize(), and with it its members'
    s >> back;

    expect( ( back.name == "north" ) && ( back.interval == 250 ),                    "name and interval came back" );
    expect( ( back.calibration.offset == -12 ) && ( back.calibration.gain == 1020 ), "the calibration came back, a member that wrote itself" );
    expect( back.limits == north.limits,                                              "the list came back: a container of the library writes itself as well" );
    expect( s.Size() == 0,                                                            "the record was read whole: the serialiser is empty" );

    /*
     * over a link: the bytes as an array, and back on the other side
     */
    std::vector<uint8_t> payload;

    s << north;

    uint32_t bytes = s.ToArray( payload );

    expect( ( bytes == payload.size() ) && ( s.Size() == 0 ), "ToArray() took every byte out: the serialiser is empty" );

    mA::serializer<> received;
    station_t        remote;

    received.FromArray( payload );
    received >> remote;
    expect( ( remote.name == "north" ) && ( remote.limits.Count() == 3 ), "FromArray() on the other side: the same station" );

    /*
     * a record of firmware 1, as it wrote it: version 1, name, interval
     */
    station_t south;

    s << uint32_t( 1 ) << std::string( "south" ) << uint32_t( 500 );
    s >> south;

    expect( ( south.name == "south" ) && ( south.interval == 500 ),          "a record of version 1 is read" );
    expect( ( south.calibration.gain == 1000 ) && south.limits.IsEmpty(),    "what version 2 added keeps its defaults" );

    /*
     * a record that ends early: version 2, the name, and nothing after it
     */
    station_t east;

    east.interval = 777;
    s << uint32_t( 2 ) << std::string( "east" );
    s >> east;

    expect( ( east.name == "east" ) && ( east.interval == 777 ), "what came is read; the members past the end keep their values" );

    finish();
}, 10, example::STACK );

int main()
{
    mP::kernel::Run();
}
