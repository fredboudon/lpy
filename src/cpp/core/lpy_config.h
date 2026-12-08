/* -*-c++-*-
 *  ----------------------------------------------------------------------------
 *
 *       L-Py: L-systems in Python
 *
 *       Copyright 2003-2008 UMR Cirad/Inria/Inra Dap - Virtual Plant Team
 *
 *       File author(s): F. Boudon (frederic.boudon@cirad.fr)
 *
 *  ----------------------------------------------------------------------------
 *
 *                      GNU General Public Licence
 *
 *       This program is free software; you can redistribute it and/or
 *       modify it under the terms of the GNU General Public License as
 *       published by the Free Software Foundation; either version 2 of
 *       the License, or (at your option) any later version.
 *
 *       This program is distributed in the hope that it will be useful,
 *       but WITHOUT ANY WARRANTY; without even the implied warranty of
 *       MERCHANTABILITY or FITNESS For A PARTICULAR PURPOSE. See the
 *       GNU General Public License for more details.
 *
 *       You should have received a copy of the GNU General Public
 *       License along with this program; see the file COPYING. If not,
 *       write to the Free Software Foundation, Inc., 59
 *       Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 *
 *  ----------------------------------------------------------------------------
 */


#ifndef __lpy_config_h__
#define __lpy_config_h__

/* ----------------------------------------------------------------------- */

/*! \def LPY_NODLL
    \brief Not creating dll

    Uncomment to use this functionnality
        Do nothing on other platform than windows
*/
/*! \def LPY_DLL
    \brief Using lib as a dll

    Uncomment to use this functionnality
        Do nothing on other platform than windows
*/
/*! \def LPY_MAKEDLL
    \brief Creating dll

    Uncomment to use this functionnality
        Do nothing on other platform than windows
*/
#if defined(_WIN32)
#if defined(LPY_NODLL)
#undef LPY_MAKEDLL
#undef LPY_DLL
#else
#ifndef LPY_DLL
#define LPY_DLL
#endif
#endif

#if defined(LPY_MAKEDLL)
#ifndef LPY_DLL
#define LPY_DLL
#endif
#endif

#ifdef LPY_DLL

#ifdef LPY_MAKEDLL             /* create a Geom DLL library */
#define LPY_API  __declspec(dllexport)
#undef LPY_FWDEF
#else                                                   /* use a Geom DLL library */
#define LPY_API  __declspec(dllimport)
#endif

#define LPY_TEMPLATE_API(T) template class LPY_API T;
#endif

#else // OS != _WIN32

#undef LPY_MAKEDLL             /* ignore these for other platforms */
#undef LPY_DLL

#endif

#ifndef LPY_API
#define LPY_API
#define LPY_TEMPLATE_API(T) 
#endif


/* ----------------------------------------------------------------------- */

namespace lpy {
namespace core {}
namespace python {}
namespace cpp {}
}

#define LPY_NAMESPACE
#define LPY_NAMESPACE_NAME lpy
#define LPY_BEGIN_NAMESPACE namespace lpy {
#define LPY_END_NAMESPACE }
#define LPY_USING_NAMESPACE using namespace lpy;
#define LPY_USING(obj) using lpy::obj;
#define LPY(obj) lpy::obj

// #define LPY_DEBUG

/* ----------------------------------------------------------------------- */

// __config_h__
#endif
