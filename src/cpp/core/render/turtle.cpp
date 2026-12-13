/* ---------------------------------------------------------------------------
 #
 #       L-Py: L-systems in Python
 #
 #       Copyright 2003-2008 UMR Cirad/Inria/Inra Dap - Virtual Plant Team
 #
 #       File author(s): F. Boudon (frederic.boudon@cirad.fr)
 #
 # ---------------------------------------------------------------------------
 #
 #                      GNU General Public Licence
 #
 #       This program is free software; you can redistribute it and/or
 #       modify it under the terms of the GNU General Public License as
 #       published by the Free Software Foundation; either version 2 of
 #       the License, or (at your option) any later version.
 #
 #       This program is distributed in the hope that it will be useful,
 #       but WITHOUT ANY WARRANTY; without even the implied warranty of
 #       MERCHANTABILITY or FITNESS For A PARTICULAR PURPOSE. See the
 #       GNU General Public License for more details.
 #
 #       You should have received a copy of the GNU General Public
 #       License along with this program; see the file COPYING. If not,
 #       write to the Free Software Foundation, Inc., 59
 #       Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 #
 # ---------------------------------------------------------------------------
 */


#include "turtle.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <plantgl/scenegraph/pgl_version.h>

namespace lpy::core::render {
TOOLS_USING_NAMESPACE
PGL_USING_NAMESPACE


/*---------------------------------------------------------------------------*/

namespace {

struct TurtleModule {
    TurtleModule(std::string name, std::string doc, ModuleClass::eCategory category = ModuleClass::eNone)
        : name(std::move(name)), doc(std::move(doc)), category(category) {}
    TurtleModule(std::string name, std::string alias, std::string doc,
                 ModuleClass::eCategory category = ModuleClass::eNone)
        : TurtleModule(std::move(name), std::move(doc), category) { this->alias = std::move(alias); }

    virtual ~TurtleModule() = default;
    virtual void interpret(TurtleArguments&, PGL::Turtle&) {}
    std::string name, alias, doc;
    ModuleClass::eCategory category;
};

std::unordered_map<const ModuleClass*, std::unique_ptr<TurtleModule>> turtleModules;

ModuleClassPtr registerModule(std::unique_ptr<TurtleModule> renderer)
{
    auto& table = ModuleClassTable::get();
    auto type = table.getClass(renderer->name);
    type->markPredefined(renderer->doc, renderer->category);
    if (!renderer->alias.empty()) table.alias(renderer->alias, type);
    ModuleClass::getPredefinedClasses().push_back(type);
    turtleModules.emplace(type.get(), std::move(renderer));
    return type;
}

#define DeclaredModule(modname) modname##ModuleClass
#define DeclareModuleEnd };

#define DeclareModuleBegin(modname, doc, category) \
class DeclaredModule(modname) : public TurtleModule  { \
public: \
	DeclaredModule(modname) (const std::string& name) :  TurtleModule(name,doc,ModuleClass::category) { } \
	DeclaredModule(modname) (const std::string& name, const std::string& alias) :  TurtleModule(name,alias,doc,ModuleClass::category) { } \
	~DeclaredModule(modname)() {} \
	void interpret(TurtleArguments& m, PGL::Turtle& t) override

#define DeclareSimpleModule(modname,doc,category) DeclareModuleBegin(modname,doc,category) { t.modname(); } DeclareModuleEnd
#define DeclareModuleReal1(modname,doc,category) \
	DeclareModuleBegin(modname,doc,category) {  \
		switch (m.size()) { \
			case 0:  t.modname(); break; \
			default:  t.modname(m.real(0)); break; } \
     } \
	DeclareModuleEnd \

DeclareSimpleModule(push,"Push the state in the stack.",eStructure)
DeclareSimpleModule(pop,"Pop last state from turtle stack and make it the its current state.",eStructure)


DeclareModuleBegin(F, "Move forward and draw. Params: 'length , topradius'.",ePrimitive)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:  t.F(); break;
		case 1:  t.F(m.real(0)); break;
		default: t.F(m.real(0),m.real(1)); break;
	}
}
DeclareModuleEnd

DeclareModuleBegin(f, "Move forward and without draw. Params: 'length'.",ePrimitive)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:  t.f(); break;
		default:  t.f(m.real(0)); break;
	}
}
DeclareModuleEnd

DeclareModuleBegin(nF,"Produce a n steps path of a given length and varying radius. Params : 'length, dlength [, radius = 1, radiusvariation = None]'.",ePrimitive)
{
#if PGL_VERSION >= 0x020F00
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:
		case 1:
			m.warning("missing argument to nF"); break;
		case 2:
            t.nF(m.real(0),m.real(1)); break;
		case 3:
            t.nF(m.real(0),m.real(1),m.real(2)); break;
		default:
            t.nF(m.real(0),m.real(1),m.real(2),m.get<QuantisedFunctionPtr>(3));
			break;
	}
#endif
}
DeclareModuleEnd


DeclareModuleBegin(GetPos,"Request position vector information. Params : 'x,y,z' or 'v' (optional, default=Vector3, filled by Turtle).",eRequest)
{ m.setVector(t.getPosition()); }
DeclareModuleEnd

DeclareModuleBegin(GetHead,"Request heading vector information. Params : 'x,y,z' or 'v' (optional, default=Vector3, filled by Turtle).",eRequest)
{ m.setVector(t.getHeading()); }
DeclareModuleEnd

DeclareModuleBegin(GetUp,"Request up vector information. Params : 'x,y,z' or 'v' (optional, default=Vector3, filled by Turtle).",eRequest)
{ m.setVector(t.getUp()); }
DeclareModuleEnd

DeclareModuleBegin(GetLeft,"Request left vector information. Params : 'x,y,z' or 'v' (optional, default=Vector3, filled by Turtle).",eRequest)
{ m.setVector(t.getLeft()); }
DeclareModuleEnd

DeclareModuleBegin(GetRight,"Request right vector information. Params : 'x,y,z' or 'v' (optional, default=Vector3, filled by Turtle).",eRequest)
{ m.setVector(-t.getLeft()); }
DeclareModuleEnd

DeclareModuleBegin(GetFrame,"Request turtle frame information. Params : 'p,h,u,l' (optional, filled by Turtle).",eRequest)
{ m.setFrame(t.getPosition(),t.getHeading(),t.getUp(),t.getLeft()); }
DeclareModuleEnd

DeclareSimpleModule(startGC, "Start a new generalized cylinder.",ePrimitive)
DeclareSimpleModule(stopGC,  "Pop generalized cylinder from the stack and render it.",ePrimitive)
DeclareSimpleModule(startPolygon,"Start a new polygon.",ePrimitive)
DeclareSimpleModule(polygonPoint,"Add a point for polygon.",ePrimitive)
DeclareModuleBegin(stopPolygon,"Pop a polygon from the stack and render it. Params : concavetest (default=False).",ePrimitive)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:  t.stopPolygon(); break;
		default:  t.stopPolygon(m.boolean(0)); break;
	}
}
DeclareModuleEnd


DeclareModuleBegin(MoveTo,"Set the turtle position. Params : 'x, y, z' or 'v' (optionals, default = None for not changing specific coordinates).",ePosition)
{
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  t.move(); break;
         case 1:
           {
              const auto ex = m.extract<Vector3>(0);
              if (ex.check()) { t.move(ex());}
              else {
                real_t y = t.getPosition().y();
                real_t z = t.getPosition().z();
                t.move(m.real(0),y,z);
              }
              break;
           }
         case 2:  {
            real_t x = 0;
            if (m.isNone(0)){ x = t.getPosition().x(); }
            else x = m.real(0);
            real_t y = 0;
            if (m.isNone(1)){ y = t.getPosition().y(); }
            else y = m.real(1);
            real_t z = t.getPosition().z();
            t.move(x,y,z); break;
        }
         default: {
            real_t x = 0;
            if (m.isNone(0)){ x = t.getPosition().x(); }
            else x = m.real(0);
            real_t y = 0;
            if (m.isNone(1)){ y = t.getPosition().y(); }
            else y = m.real(1);
            real_t z = 0;
            if (m.isNone(2)){ z = t.getPosition().z(); }
            else z = m.real(2);
            t.move(x,y,z); break;
        }
	}
}
DeclareModuleEnd



DeclareModuleBegin(moveRel,"Move relatively from current the turtle position. Params : 'x, y, z' or 'v'(optionals, default = 0).",ePosition)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  break;
         case 1:
           {
              const auto ex = m.extract<Vector3>(0);
              if (ex.check()) { t.shift(ex());}
              else t.shift(m.real(0));
              break;
           }
         case 2:  t.shift(m.real(0),m.real(1)); break;
         default: t.shift(m.real(0),m.real(1),m.real(2)); break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(lineTo,"Trace line to (x,y,z) without changing the orientation. Params : 'x, y, z, topdiameter' or 'v, topdiameter' (optionals, default = 0).",ePrimitive)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  break;
         case 1:
           {
              const auto ex = m.extract<Vector3>(0);
              if (ex.check()) { t.lineTo(ex());}
              else t.lineTo(m.real(0),0,0); break;
           }
         case 2:
           {
                const auto ex = m.extract<Vector3>(0);
                if (ex.check()) { t.lineTo(ex(),m.real(1));}
                else t.lineTo(m.real(0),m.real(1)); break;
           }
         case 3:  t.lineTo(m.real(0),m.real(1),m.real(2)); break;
         default: t.lineTo(m.real(0),m.real(1),m.real(2),m.real(3)); break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(orientedLineTo,"Trace line toward (x,y,z) and change the orientation. Params : 'x, y, z, topdiameter' or 'v, topdiameter' (optionals, default = 0).",ePrimitive)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  break;
         case 1:
             {
                 const auto ex = m.extract<Vector3>(0);
                if (ex.check()) { t.oLineTo(ex());}
                else t.oLineTo(m.real(0));
                break;
             }
         case 2:
             {
                const auto ex = m.extract<Vector3>(0);
                if (ex.check()) { t.oLineTo(ex(),m.real(1));}
                else t.oLineTo(m.real(0),m.real(1));
                break;
             }
         case 3:  t.oLineTo(m.real(0),m.real(1),m.real(2)); break;
         default: t.oLineTo(m.real(0),m.real(1),m.real(2),m.real(3)); break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(pinPoint,"Orient turtle toward (x,y,z) . Params : 'x, y, z' or 'v' (optionals, default = 0).",eRotation)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  break;
         case 1:
             {
                const auto ex = m.extract<Vector3>(0);
                if (ex.check()) { t.pinpoint(ex());}
                else t.pinpoint(m.real(0));
                break;
             }
         case 2:  t.pinpoint(m.real(0),m.real(1)); break;
         default: t.pinpoint(m.real(0),m.real(1),m.real(2)); break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(lineRel,"Trace line to pos+(x,y,z) without changing the orientation. Params : 'x, y, z, topdiameter' or 'v, topdiameter'(optionals, default = 0).",ePrimitive)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  break;
         case 1:
             {
                const auto ex = m.extract<Vector3>(0);
                if (ex.check()) { t.lineRel(ex());}
                else t.lineRel(m.real(0),0,0);
                break;
             }
         case 2:
             {
                const auto ex = m.extract<Vector3>(0);
                if (ex.check()) { t.lineRel(ex(),m.real(1));}
                else t.lineRel(m.real(0),m.real(1)); break;
             }
         case 3:  t.lineRel(m.real(0),m.real(1),m.real(2)); break;
         default: t.lineRel(m.real(0),m.real(1),m.real(2),m.real(3)); break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(oLineRel,"Trace line toward pos+(x,y,z) and change the orientation. Params : 'x, y, z, topdiameter' or 'v, topdiameter' (optionals, default = 0).",ePrimitive)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  break;
         case 1:
             {
                 const auto ex = m.extract<Vector3>(0);
                 if (ex.check()) { t.oLineRel(ex());}
                 else t.oLineRel(m.real(0));
                 break;
             }
         case 2:
             {
                 const auto ex = m.extract<Vector3>(0);
                 if (ex.check()) { t.oLineRel(ex(),m.real(1));}
                 else t.oLineRel(m.real(0),m.real(1)); break;
             }
         case 3:  t.oLineRel(m.real(0),m.real(1),m.real(2)); break;
         default: t.oLineRel(m.real(0),m.real(1),m.real(2),m.real(3)); break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(pinPointRel,"Orient turtle toward pos+(x,y,z) . Params : 'x, y, z' or 'v' (optionals, default = 0).",eRotation)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  break;
         case 1:
            {
                 const auto ex = m.extract<Vector3>(0);
                 if (ex.check()) { t.pinpointRel(ex());}
                 else t.pinpointRel(m.real(0));
                 break;
            }
         case 2:  t.pinpointRel(m.real(0),m.real(1)); break;
         default: t.pinpointRel(m.real(0),m.real(1),m.real(2)); break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(SetHead,"Set the turtle Heading and Up vector. Params: 'hx, hy, hz, ux, uy, uz' or 'h,v' (optionals, default=0,0,1, 1,0,0).",eRotation)
{
	size_t nbargs = m.size();
    Vector3 h;
    Vector3 u;
    bool withu = false;
	switch (nbargs) {
      case 0:  t.setHead(); return;
      case 1:
      {
          const auto ex = m.extract<Vector3>(0);
          if (ex.check()) h = ex();
          else h = Vector3(m.real(0),0,0);
          break;
      }
      case 2:
       {
            const auto ex = m.extract<Vector3>(0);
		    if (ex.check()) {
                  h = ex();
                  u = m.get<Vector3>(1);
                  withu = true;
            }
		    else h = Vector3(m.real(0),m.real(1));
            break;
       }
      case 3:
          {
            h = Vector3(m.real(0),m.real(1),m.real(2));
            break;
          }
      case 4:
          {
            h = Vector3(m.real(0),m.real(1),m.real(2));
            u = Vector3(m.real(3));
            withu = true;
            break;
          }
      case 5:
          {
            h = Vector3(m.real(0),m.real(1),m.real(2));
            u = Vector3(m.real(3),m.real(4));
            withu = true;
            break;
          }
      default:
          {
            h = Vector3(m.real(0),m.real(1),m.real(2));
            u = Vector3(m.real(3),m.real(4),m.real(5));
            withu = true;
            break;
          }
    }
    real_t l = h.normalize();
    if (l < GEOM_EPSILON)
        m.error("SetHead should have a valid heading direction");
    else if (!withu) t.pinpointRel(h);
    else {
        l = u.normalize();
        if (l < GEOM_EPSILON) {
            m.warning("SetHead should have a valid up direction");
            t.pinpointRel(h);
        }
        else t.setHead(h,u);
    }

}
DeclareModuleEnd

DeclareModuleBegin(eulerAngles,"Set the orientation of the turtle from the absolute euler angles. Params: 'azimuth, elevation, roll' (optionals, default=180,90,0).",eRotation)
{
    size_t nbargs = m.size();
    real_t azimuth = 180;
    real_t elevation = 90;
    real_t roll = 0;
    switch (nbargs) {
      case 0:  t.eulerAngles(); return;
      case 1:
      {
        azimuth = m.real(0);
        break;
      }
      case 2:
       {
        azimuth = m.real(0);
        elevation = m.real(1);
        break;
       }
      default:
       {
        azimuth = m.real(0);
        elevation = m.real(1);
        roll = m.real(2);
        break;
       }
    }
#if PGL_VERSION >= 0x021400
    t.eulerAngles(azimuth,elevation,roll);
#else
    t.setHead(1,0,0,0,0,1);
    t.left(azimuth);
    t.up(elevation);
    t.rollL(roll);
#endif
}
DeclareModuleEnd

DeclareModuleReal1(left,  "Turn left  around Up vector. Params : 'angle' (optional, in degrees).",eRotation)
DeclareModuleReal1(right, "Turn right around Up vector. Params : 'angle' (optional, in degrees).",eRotation)
DeclareModuleReal1(up,    "Pitch up around Left vector. Params : 'angle' (optional, in degrees).",eRotation)
DeclareModuleReal1(down,  "Pitch down around Left vector. Params : 'angle' (optional, in degrees).",eRotation)
DeclareModuleReal1(rollL, "Roll left  around Heading vector. Params : 'angle' (optional, in degrees).",eRotation)
DeclareModuleReal1(rollR, "Roll right  around Heading vector. Params : 'angle' (optional, in degrees).",eRotation)
DeclareModuleReal1(iRollL, "Roll left intrinsically around Heading vector. Params : 'angle' (optional, in degrees).",eRotation)
DeclareModuleReal1(iRollR, "Roll right intrinsically around Heading vector. Params : 'angle' (optional, in degrees).",eRotation)

#if PGL_VERSION >= 0x020501
DeclareSimpleModule(turnAround, "Turn around 180deg the Up vector.",eRotation)
#else
DeclareModuleBegin(turnAround,eRotation)
{ t.left(180); }
DeclareModuleEnd

#ifdef _MSC_VER
#pragma message("You should upgrade your version of PlantGL.")
#else
#warning You should upgrade your version of PlantGL.
#endif
#endif

DeclareModuleBegin(rollToVert, "Roll to Vertical : Roll the turtle around the H axis so that H and U lie in a common vertical plane with U closest to up",eRotation)
{
 #if PGL_VERSION >= 0x021500
    switch(m.size()){
        case 0: t.rollToVert(); break;
        default: t.rollToVert(m.real(0)); break;
    }
#else
    t.rollToVert();
#ifdef _MSC_VER
#pragma message("RollToVert module with parameter will be disabled. Upgrade PlantGL.")
#else
#warning RollToVert module with parameter will be disabled. Upgrade PlantGL.
#endif

#endif
}
DeclareModuleEnd

DeclareModuleBegin(rollToHorizontal, "Roll to Horizontal : Roll the turtle so that H lie in the horizontal plane",eRotation)
{
#if PGL_VERSION >= 0x021500
    switch(m.size()){
        case 0: t.rollToHorizontal(); break;
        default: t.rollToHorizontal(m.real(0)); break;
    }
#else

#ifdef _MSC_VER
#pragma message("RollToHorizontal module will be disabled. Upgrade PlantGL.")
#else
#warning RollToHorizontal module will be disabled. Upgrade PlantGL.
#endif
#endif
}
DeclareModuleEnd

DeclareModuleReal1(sphere,"Draw a sphere. Params : 'radius' (optional, should be positive, default = line width).",ePrimitive)
DeclareModuleReal1(circle,"Draw a circle. Params : 'radius' (optional, should be positive, default = line width).",ePrimitive)

DeclareModuleBegin(box,"Draw a box. Params : 'length','topradius'.",ePrimitive)
{
 #if PGL_VERSION >= 0x021300
    switch(m.size()){
        case 0: t.box(); break;
        case 1: t.box(m.real(0)); break;
        default:
           t.box(m.real(0),m.real(1)); break;
    }
#endif
}
DeclareModuleEnd

DeclareModuleBegin(quad,"Draw a quad. Params : 'length','topradius'.",ePrimitive)
{
 #if PGL_VERSION >= 0x021300
    switch(m.size()){
        case 0: t.quad(); break;
        case 1: t.quad(m.real(0)); break;
        default:
           t.quad(m.real(0),m.real(1)); break;
    }
#endif
}
DeclareModuleEnd


DeclareModuleBegin(label,"Draw a text label. Params : 'text','size'.",ePrimitive)
{
	if(m.empty())m.warning("Argument missing for module "+m.name());
	else
  {
 #if PGL_VERSION >= 0x021200
   int size = -1;
    if (m.size() >= 2) size = m.integer(1);
    t.label(m.string(0),size);
#else
    t.label(m.string(0));
#endif
  }
}
DeclareModuleEnd

DeclareModuleBegin(incWidth,"Increase the current line width or set it if a parameter is given. Params : 'width' (optional).",eWidth)
{
	if (m.empty())t.incWidth();
	else t.setWidth(m.real(0));
}
DeclareModuleEnd

DeclareModuleBegin(decWidth,"Decrease the current line width or set it if a parameter is given. Params : 'width' (optional).",eWidth)
{
	if (m.empty())t.decWidth();
	else t.setWidth(m.real(0));
}
DeclareModuleEnd

DeclareModuleBegin(setWidth,"Set current line width. Params : 'width'.",eWidth)
{
	if(m.empty())m.warning("Argument missing for module "+m.name());
	else t.setWidth(m.real(0));
}
DeclareModuleEnd

DeclareModuleBegin(incColor,"Increase the current material index or set it if a parameter is given. Params : 'index' (optional, positive int).",eColor)
{
	if (m.empty())t.incColor();
	else t.setColor(m.integer(0));
}
DeclareModuleEnd

DeclareModuleBegin(decColor,"Decrease the current material index or set it if a parameter is given. Params : 'index' (optional, positive int).",eColor)
{
	if (m.empty())t.decColor();
	else t.setColor(m.integer(0));
}
DeclareModuleEnd

DeclareModuleBegin(setColor,"Set the current material. Params : 'index' (positive int) or 'r,g,b[,a]' or 'material'.",eColor)
{
    if(m.empty()) t.setColor(t.getColor());
    else {
        int nbatt = m.size();
        if (nbatt == 1) {
            const auto appextractor = m.extract<PGL::AppearancePtr>(0);
            if (appextractor.check()) t.setCustomAppearance(appextractor());
            else t.setColor(m.integer(0));
        }
        else if (nbatt >= 3) {
            Material * mat = new Material(Color3(m.get<uchar_t>(0),m.get<uchar_t>(1),m.get<uchar_t>(2)),1);
            if (nbatt >= 4) mat->getTransparency() = m.get<uchar_t>(3) / 255.f;
            t.setCustomAppearance(AppearancePtr(mat));
        }
    }
}
DeclareModuleEnd


DeclareModuleBegin(interpolateColors,"Set the current material. Params : 'index1', 'index2', 'alpha' .",eColor)
{
#if PGL_VERSION >= 0x021300
    size_t nbargs = m.size();
    switch (nbargs) {
         case 0:
         case 1:
           {
            m.warning("Argument missing for module "+m.name());
              break;
           }
         case 2:
            t.interpolateColors(m.integer(0),m.integer(1)); break;
         default:
            t.interpolateColors(m.integer(0),m.integer(1),m.real(2)); break;
    }
#else
#ifdef _MSC_VER
#pragma message("InterpolateColors module will be disabled. Upgrade PlantGL.")
#else
#warning InterpolateColors module will be disabled. Upgrade PlantGL.
#endif
#endif
}
DeclareModuleEnd


DeclareModuleBegin(textureBaseColor,"Set the base color of the texture. Params : 'index' (positive int) or 'r,g,b[,a]' or 'material'.",eTexture)
{
#if PGL_VERSION >= 0x021500
    if(!m.empty()) {
        int nbatt = m.size();
        if (nbatt == 1) {
            const auto appextractor = m.extract<PGL::MaterialPtr>(0);
            if (appextractor.check()) t.setTextureBaseColor(Color4(appextractor()->getDiffuseColor(), appextractor()->getTransparency()));
            else t.setTextureBaseColor(m.integer(0));
        }
        else if (nbatt >= 3) {
            Color4 c(m.get<uchar_t>(0),m.get<uchar_t>(1),m.get<uchar_t>(2),0);
            if (nbatt >= 4) c.getAlpha() = m.get<uchar_t>(3) / 255.f;
            t.setTextureBaseColor(c);
        }
    }
#else
#ifdef _MSC_VER
#pragma message("TextureBaseColor module will be disabled. Upgrade PlantGL.")
#else
#warning TextureBaseColor module will be disabled. Upgrade PlantGL.
#endif
#endif
}
DeclareModuleEnd

DeclareModuleBegin(interpolateTextureBaseColors,"Set the base color of the texture from interpolation of 2 predefined material. Params : 'index1', 'index2', 'alpha' .",eTexture)
{
#if PGL_VERSION >= 0x021500
    size_t nbargs = m.size();
    switch (nbargs) {
         case 0:
         case 1:
           {
            m.warning("Argument missing for module "+m.name());
              break;
           }
         case 2:
            t.interpolateTextureBaseColors(m.integer(0),m.integer(1)); break;
         default:
            t.interpolateTextureBaseColors(m.integer(0),m.integer(1),m.real(2)); break;
    }
#else
#ifdef _MSC_VER
#pragma message("InterpolateTextureBaseColors module will be disabled. Upgrade PlantGL.")
#else
#warning InterpolateColors module will be disabled. Upgrade PlantGL.
#endif
#endif
}

DeclareModuleEnd
DeclareModuleBegin(divScale,"Divides the current turtle scale by a scale factor, Params : 'scale_factor' (optional, default = 1.0).",eScale)
{
	if (m.empty())t.divScale();
	else t.divScale(m.real(0));
}
DeclareModuleEnd

DeclareModuleBegin(multScale,"Multiplies the current turtle scale by a scale factor, Params : 'scale_factor' (optional, default = 1.0).",eScale)
{
	if (m.empty())t.multScale();
	else t.multScale(m.real(0));
}
DeclareModuleEnd

DeclareModuleBegin(scale,"Set the current turtle scale, Params : 'scale' (optional, default = 1.0).",eScale)
{
	if (m.empty())t.scale();
	else t.scale(m.real(0));
}
DeclareModuleEnd

DeclareModuleBegin(surface,"Draw the predefined surface at the turtle's current location and orientation. Params : 'surface_name' (by default, 'l' exists), 'scale_factor' (optional, default= 1.0, should be positive).",ePrimitive)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:  m.warning("Argument missing for module "+m.name()); break;
		case 1:  t.surface(m.string(0),1); break;
		default: t.surface(m.string(0), m.real(1)); break;
	}
}
DeclareModuleEnd

DeclareModuleBegin(pglshape,"Draw a geometry at the turtle's current location and orientation. Params : 'geometric_model', 'scale_factor' (optional, should be positive) or 'shape' or 'scene' or 'material'.",ePrimitive)
{
	if(m.empty())m.warning("Argument missing for module "+m.name());
	else {
		PGL::PglTurtle * pg = dynamic_cast<PGL::PglTurtle *>(&t);
		if (pg) {
#if PGL_VERSION >= 0x020701
			if (m.size() == 1){
                const auto geomextractor = m.extract<PGL::GeometryPtr>(0);
				if(geomextractor.check())pg->customGeometry(geomextractor());
                else {
                    const auto appextractor = m.extract<PGL::AppearancePtr>(0);
                    if (appextractor.check()) pg->setCustomAppearance(appextractor());
                    else {
                        const auto shextractor = m.extract<PGL::ShapePtr>(0);
                        if (shextractor.check()) {
                            PGL::ShapePtr sh = shextractor();
                            pg->setCustomAppearance(sh->getAppearance());
                            pg->customGeometry(sh->getGeometry());
                            pg->removeCustomAppearance();
                        }
                        else {
                            const auto scextractor = m.extract<PGL::ScenePtr>(0);
                            if (scextractor.check()) {
                                PGL::ScenePtr sc = scextractor();
                                for(Scene::const_iterator it = sc->begin(); it != sc->end(); ++it){
                                    PGL::ShapePtr sh = dynamic_pointer_cast<PGL::Shape>(*it);
                                    if (sh) {
                                        pg->setCustomAppearance(sh->getAppearance());
                                        pg->customGeometry(sh->getGeometry());
                                    }
                                }
                                pg->removeCustomAppearance();
                            }
                            else { m.warning("Cannot find geometry for module "+m.name()); }
                        }

                    }
                }
            }
			else
				pg->customGeometry(m.get<PGL::GeometryPtr>(0),m.real(1));
#else
#ifdef _MSC_VER
#pragma message("Second argument of @g will be disabled. Upgrade PlantGL.")
#else
#warning Second argument of @g will be disabled. Upgrade PlantGL.
#endif
			pg->customGeometry(m.get<PGL::GeometryPtr>(0));
#endif
		}
	}
}
DeclareModuleEnd

DeclareModuleBegin(Frame,"Draw the current turtle frame as 3 arrows (red=heading,blue=up,green=left). Params : 'size' (should be positive), 'cap_heigth_ratio' (in [0,1]), 'cap_radius_ratio' (should be positive).",ePrimitive)
{
#if PGL_VERSION >= 0x020A00
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:  t.frame(); break;
		case 1:  t.frame(m.real(0)); break;
		case 2:  t.frame(m.real(0), m.real(1)); break;
		case 3:  t.frame(m.real(0), m.real(1), m.real(2)); break;
		case 4:  t.frame(m.real(0), m.real(1), m.real(2), m.real(3)); break;
		default: t.frame(m.real(0), m.real(1), m.real(2), m.real(3), m.real(4)); break;
	}
#else
#ifdef _MSC_VER
#pragma message("Frame module will be disabled. Upgrade PlantGL.")
#else
#warning Frame module will be disabled. Upgrade PlantGL.
#endif
#endif
}
DeclareModuleEnd

DeclareModuleBegin(Arrow,"Draw an arrow. Params : 'size' (should be positive), 'cap_heigth_ratio' (in [0,1]), 'cap_radius_ratio' (should be positive).",ePrimitive)
{
#if PGL_VERSION >= 0x030100
    size_t nbargs = m.size();
    switch (nbargs) {
        case 0:  t.arrow(); break;
        case 1:  t.arrow(m.real(0)); break;
        case 2:  t.arrow(m.real(0), m.real(1)); break;
        default:  t.arrow(m.real(0), m.real(1), m.real(2)); break;
    }
#else
#ifdef _MSC_VER
#pragma message("Arrow module will be disabled. Upgrade PlantGL.")
#else
#warning Arrow module will be disabled. Upgrade PlantGL.
#endif
#endif
}
DeclareModuleEnd

DeclareModuleBegin(elasticity,"Set Branch Elasticity. Params : 'elasticity' (optional, default= 0.0, should be between [0,1]).",eTropism)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 1:  {
				real_t val = m.real(0);
				if (val < 0 || val > 1) m.warning("Invalid elasticity value");
				else t.setElasticity(val);
				 }
			break;
		default: t.setElasticity(); break;
	}
}
DeclareModuleEnd

DeclareModuleBegin(tropism,"Set Tropism. Params : 'tropism' (optional, Vector3, default= (1,0,0)).",eTropism)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0: t.setTropism(); break;
		case 1:{
			const auto ex = m.extract<Vector3>(0);
			if (ex.check()) t.setTropism(ex());
			else t.setTropism(m.real(0));
			   }
			break;
		case 2:{
			const auto ex = m.extract<Vector2>(0);
			if (ex.check()) t.setTropism(Vector3(ex(),0));
			else t.setTropism(m.real(0),m.real(1));
			   }
			break;
		case 3:
		default:
			t.setTropism(m.real(0),m.real(1),m.real(2));
			break;
	}
}
DeclareModuleEnd

DeclareModuleBegin(elasticityPerLengthUnit,"Set Branch Elasticity Per Length Unit. Params : 'elasticityPerLengthUnit' (optional, default= 0.0, should be between [0,1]).",eTropism)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 1:  {
				real_t val = m.real(0);
				if (val < 0 || val > 1) m.warning("Invalid elasticity value");
				else t.setElasticityPerLengthUnit(val);
				 }
			break;
		default: t.setElasticityPerLengthUnit(); break;
	}
}
DeclareModuleEnd

DeclareModuleBegin(setcontour,"Set Cross Section of Generalized Cylinder. Params : 'Curve2D [, ccw]'.",ePrimitive)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0: m.warning("missing argument to SetContour"); break;
		case 1:
			t.setCrossSection(m.get<Curve2DPtr>(0));
			break;
		case 2:
			t.setCrossSection(m.get<Curve2DPtr>(0),m.get<bool>(1));
			break;
	}
}
DeclareModuleEnd


DeclareModuleBegin(sectionResolution,"Set Resolution of Section of Cylinder. Params : 'resolution' (int).",ePrimitive)
{
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0: m.warning("missing argument to SectionResolution"); break;
		default:
			t.setSectionResolution(m.integer(0));
			break;
	}
}
DeclareModuleEnd

DeclareModuleBegin(setguide,"Set Guide for turtle tracing. Params : 'Curve[2D|3D], length [,yorientation, ccw]'.",ePrimitive)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:
			t.clearGuide(); break;
		case 1:
			m.warning("missing argument to SetGuide"); break;
		default:
			const auto ec2d = m.extract<Curve2DPtr>(0);
			if (ec2d.check()) {
				if(nbargs == 2) t.setGuide(ec2d(),m.real(1));
				else if(nbargs == 3) t.setGuide(ec2d(),m.real(1),m.get<bool>(2));
				else t.setGuide(ec2d(),m.real(1),m.get<bool>(2),m.get<bool>(3));
			}
			else t.setGuide(m.get<LineicModelPtr>(0),m.real(1));
			break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(endguide,"End Guide for turtle tracing.",ePrimitive)
{
#if PGL_VERSION >= 0x020B00
	t.clearGuide();
#endif
}
DeclareModuleEnd

DeclareModuleBegin(positiononguide,"Set position on Guide for turtle tracing.",ePrimitive)
{
#if PGL_VERSION >= 0x020B00
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:
			m.warning("missing argument to PositionOnGuide"); break;
		default:
			t.setPositionOnGuide(m.real(0));
		break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(sweep,"Produce a sweep surface. Params : 'path, section, length, dlength [, radius = 1, radiusvariation = None]'.",ePrimitive)
{
#if PGL_VERSION >= 0x020F00
	size_t nbargs = m.size();
	switch (nbargs) {
		case 0:
		case 1:
		case 2:
		case 3:
			m.warning("missing argument to sweep"); break;
		case 4:
            {
			    const auto ec2d = m.extract<Curve2DPtr>(0);
			    if (ec2d.check()) t.sweep(ec2d(), m.get<Curve2DPtr>(1),m.real(2),m.real(3));
			    else t.sweep(m.get<LineicModelPtr>(0), m.get<Curve2DPtr>(1),m.real(2),m.real(3));
            }
            break;
		case 5:
            {
			    const auto ec2d = m.extract<Curve2DPtr>(0);
			    if (ec2d.check()) t.sweep(ec2d(), m.get<Curve2DPtr>(1),m.real(2),m.real(3),m.real(4));
			    else t.sweep(m.get<LineicModelPtr>(0), m.get<Curve2DPtr>(1),m.real(2),m.real(3),m.real(4));
            }
            break;
		default:
            {
			    const auto ec2d = m.extract<Curve2DPtr>(0);
			    if (ec2d.check()) t.sweep(ec2d(), m.get<Curve2DPtr>(1),m.real(2),m.real(3),m.real(4),m.get<QuantisedFunctionPtr>(5));
			    else t.sweep(m.get<LineicModelPtr>(0), m.get<Curve2DPtr>(1),m.real(2),m.real(3),m.real(4),m.get<QuantisedFunctionPtr>(5));
            }
			break;
	}
#endif
}
DeclareModuleEnd

DeclareModuleBegin(TextureScale,"Set the scale coefficient for texture application. Params : 'uscale, vscale' (default = 1,1) or 'scale'.",eTexture)
{
#if PGL_VERSION >= 0x020C00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  m.warning("missing argument to TextureScale");  break;
         case 1:
             {
			 real_t valueU = m.real(0);
			 if (fabs(valueU) < GEOM_EPSILON ) m.warning("invalid argument to TextureVCoeff. Should be non null.");
			 else t.setTextureScale(valueU,valueU);
			 break;
             }
         default:
			 real_t valueU = m.real(0);
			 real_t valueV = m.real(1);
			 if (fabs(valueU) < GEOM_EPSILON || fabs(valueV) < GEOM_EPSILON) m.warning("invalid argument to TextureVCoeff. Should be non null.");
			 else t.setTextureScale(valueU,valueV);
			 break;
	}
}
#endif
DeclareModuleEnd

DeclareModuleBegin(TextureUScale,"Set the u-scale coefficient for texture application. Params : 'uscale' (default = 1).",eTexture)
{
#if PGL_VERSION >= 0x020C00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  m.warning("missing argument to TextureUScale");  break;
         default:
			 real_t value = m.real(0);
			 if (fabs(value) < GEOM_EPSILON) m.warning("invalid argument to TextureUScale. Should be non null.");
			 else t.setTextureUScale(value);
			 break;
	}
}
#endif
DeclareModuleEnd

DeclareModuleBegin(TextureVScale,"Set the v-scale coefficient for texture application. Params : 'vscale' (default = 1).",eTexture)
{
#if PGL_VERSION >= 0x020C00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  m.warning("missing argument to TextureVScale");  break;
         default:
			 real_t value = m.real(0);
			 if (fabs(value) < GEOM_EPSILON) m.warning("invalid argument to TextureVScale. Should be non null.");
			 else t.setTextureVScale(value);
			 break;
	}
}
#endif
DeclareModuleEnd

DeclareModuleBegin(TextureTranslation,"Set the translation for texture application. Params : 'utranslation, vtranslation' (default = 0,0) or 'translation'.",eTexture)
{
#if PGL_VERSION >= 0x020C00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  m.warning("missing argument to TextureTranslation");  break;
         case 1:  t.setTextureTranslation(m.get<Vector2>(0)); break;
         default:
			 t.setTextureTranslation(m.real(0),m.real(1));
			 break;
	}
}
#endif
DeclareModuleEnd

DeclareModuleBegin(TextureRotation,"Set the rotation for texture application. Params : 'angle, urotcenter, vrotcenter' (default = 0,0.5,0.5) or 'angle, rotcenter'.",eTexture)
{
#if PGL_VERSION >= 0x020C00
	size_t nbargs = m.size();
	switch (nbargs) {
         case 0:  m.warning("missing argument to TextureTranslation"); break;
         case 1:  t.setTextureRotation(m.real(0));  break;
		 case 2:
             {
               const auto ex = m.extract<Vector2>(1);
               if (ex.check())t.setTextureRotation(m.real(0),ex());
               else t.setTextureRotation(m.real(0),m.real(1));
               break;
             }
         default:
			 t.setTextureRotation(m.real(0),m.real(1),m.real(2));
			 break;
	}
}
#endif
DeclareModuleEnd

DeclareModuleBegin(TextureTransformation,"Set the transformation for texture application. Params : 'uscale, vscale, utranslation, vtranslation, angle, urotcenter, vrotcenter' (default = 1,1,0,0,0,0.5,0.5) or 'scale, translation, angle, rotcenter'.",eTexture)
{
#if PGL_VERSION >= 0x020C00
    const auto count = m.size();
    const bool mixed = count == 4;
    if (!mixed && count != 7) {
        m.warning("TextureTransformation expects four arguments (scale, translation, angle, center) or seven scalars.");
        return;
    }

    const auto scale = mixed ? m.get<Vector2>(0) : Vector2{m.real(0), m.real(1)};
    if (fabs(scale.x()) < GEOM_EPSILON || fabs(scale.y()) < GEOM_EPSILON) {
        m.warning("TextureTransformation scale components must be nonzero.");
        return;
    }

    const auto translation = mixed ? m.get<Vector2>(1) : Vector2{m.real(2), m.real(3)};
    const auto angle = m.real(mixed ? 2 : 4);
    const auto center = mixed ? m.get<Vector2>(3) : Vector2{m.real(5), m.real(6)};
    t.setTextureTransformation(scale, translation, angle, center);
#endif
}
DeclareModuleEnd

DeclareSimpleModule(leftReflection,"The turtle change the left vector to have a symmetric behavior.",eRotation)
DeclareSimpleModule(upReflection,"The turtle change the up vector to have a symmetric behavior.",eRotation)
DeclareSimpleModule(headingReflection,"The turtle change the heading vector to have a symmetric behavior.",eRotation)

DeclareModuleBegin(startScreenProjection,"The turtle will create geometry in the screen coordinates system.",ePosition)
{
#if PGL_VERSION >= 0x021200
  t.setScreenCoordinatesEnabled(true);
  t.move(0,0,0);
#endif
}
DeclareModuleEnd

DeclareModuleBegin(endScreenProjection,"The turtle will create geometry in the world system (default behaviour).",ePosition)
{
#if PGL_VERSION >= 0x021200
  t.setScreenCoordinatesEnabled(false);
#endif
}
DeclareModuleEnd

/*---------------------------------------------------------------------------*/
} // namespace

void initializeModuleClasses()
{
    if (!ModuleClass::getPredefinedClasses().empty()) return;
    auto& table = ModuleClassTable::get();
    table.retainDeclarations(false);

	ModuleClass::None = registerModule(std::make_unique<TurtleModule>("","None", "None Module."));
	ModuleClass::LeftBracket = registerModule(std::make_unique<DeclaredModule(push)>("[","SB"));
	ModuleClass::RightBracket = registerModule(std::make_unique<DeclaredModule(pop)>("]","EB"));

	ModuleClass::ExactRightBracket = registerModule(std::make_unique<TurtleModule>("=]","Match exactly a closing bracket",ModuleClass::ePatternMatching));
	ModuleClass::F = registerModule(std::make_unique<DeclaredModule(F)>("F"));
	ModuleClass::f = registerModule(std::make_unique<DeclaredModule(f)>("f"));
	ModuleClass::nF = registerModule(std::make_unique<DeclaredModule(nF)>("nF"));
	ModuleClass::X = registerModule(std::make_unique<TurtleModule>("X","MouseIns","Module inserted just before module selected by user in visualisation.",ModuleClass::eStringManipulation));
	ModuleClass::Cut = registerModule(std::make_unique<TurtleModule>("%","Cut","Cut the remainder of the current branch in the string.",ModuleClass::eStringManipulation));
	ModuleClass::Star = registerModule(std::make_unique<TurtleModule>("*","any","Used to match any module in rules predecessor. First argument will become name of the module.",ModuleClass::ePatternMatching));
	ModuleClass::RepExp = registerModule(std::make_unique<TurtleModule>("x","repexp","Used to specify matching of a repetition of modules.",ModuleClass::ePatternMatching));
	table.alias("all", ModuleClass::RepExp);
	ModuleClass::Or = registerModule(std::make_unique<TurtleModule>("or","||","Used to specify an alternative matching of modules.",ModuleClass::ePatternMatching));
	ModuleClass::QueryPosition = registerModule(std::make_unique<DeclaredModule(GetPos)>("?P","GetPos"));
	ModuleClass::QueryHeading = registerModule(std::make_unique<DeclaredModule(GetHead)>("?H","GetHead"));
	ModuleClass::QueryUp = registerModule(std::make_unique<DeclaredModule(GetUp)>("?U","GetUp"));
	ModuleClass::QueryLeft = registerModule(std::make_unique<DeclaredModule(GetLeft)>("?L","GetLeft"));
	ModuleClass::QueryRigth = registerModule(std::make_unique<DeclaredModule(GetRight)>("?R","GetRight"));
	ModuleClass::QueryFrame = registerModule(std::make_unique<DeclaredModule(GetFrame)>("?F","GetFrame"));
	ModuleClass::StartGC = registerModule(std::make_unique<DeclaredModule(startGC)>("@Gc","StartGC"));
	ModuleClass::EndGC = registerModule(std::make_unique<DeclaredModule(stopGC)>("@Ge","EndGC"));
	ModuleClass::StartPolygon = registerModule(std::make_unique<DeclaredModule(startPolygon)>("{","BP"));
	ModuleClass::EndPolygon = registerModule(std::make_unique<DeclaredModule(stopPolygon)>("}","EP"));
	ModuleClass::PointPolygon = registerModule(std::make_unique<DeclaredModule(polygonPoint)>(".","PP"));
	ModuleClass::SetPosition = registerModule(std::make_unique<DeclaredModule(MoveTo)>("@M","MoveTo"));
	ModuleClass::SetPositionRel = registerModule(std::make_unique<DeclaredModule(moveRel)>("MoveRel"));
	ModuleClass::LineTo = registerModule(std::make_unique<DeclaredModule(lineTo)>("LineTo"));
	ModuleClass::LineOrientedTo = registerModule(std::make_unique<DeclaredModule(orientedLineTo)>("OLineTo"));
	ModuleClass::PinPoint = registerModule(std::make_unique<DeclaredModule(pinPoint)>("Pinpoint"));
	ModuleClass::LineRel = registerModule(std::make_unique<DeclaredModule(lineRel)>("LineRel"));
	ModuleClass::LineOrientedRel = registerModule(std::make_unique<DeclaredModule( oLineRel )>("OLineRel"));
	ModuleClass::PinPointRel = registerModule(std::make_unique<DeclaredModule(pinPointRel)>("PinpointRel"));
    ModuleClass::SetHeading = registerModule(std::make_unique<DeclaredModule(SetHead)>("@R","SetHead"));
    ModuleClass::EulerAngles = registerModule(std::make_unique<DeclaredModule(eulerAngles)>("EulerAngles"));
	ModuleClass::Left = registerModule(std::make_unique<DeclaredModule(left)>("+","Left"));
	ModuleClass::Right = registerModule(std::make_unique<DeclaredModule(right)>("-","Right"));
	ModuleClass::Up = registerModule(std::make_unique<DeclaredModule(up)>("^","Up"));
	ModuleClass::Down = registerModule(std::make_unique<DeclaredModule(down)>("&","Down"));
	ModuleClass::RollL = registerModule(std::make_unique<DeclaredModule(rollL)>("/","RollL"));
	ModuleClass::RollR = registerModule(std::make_unique<DeclaredModule(rollR)>("\\","RollR"));
	ModuleClass::iRollL = registerModule(std::make_unique<DeclaredModule(iRollL)>("iRollL"));
	ModuleClass::iRollR = registerModule(std::make_unique<DeclaredModule(iRollR)>("iRollR"));
	ModuleClass::TurnAround = registerModule(std::make_unique<DeclaredModule(turnAround)>("|","TurnAround"));
    ModuleClass::RollToVert = registerModule(std::make_unique<DeclaredModule(rollToVert)>("@v","RollToVert"));
    ModuleClass::RollToHorizontal = registerModule(std::make_unique<DeclaredModule(rollToHorizontal)>("@h","RollToHorizontal"));
    ModuleClass::Sphere = registerModule(std::make_unique<DeclaredModule(sphere)>("@O","Sphere"));
    ModuleClass::Box = registerModule(std::make_unique<DeclaredModule(box)>("@B","Box"));
    ModuleClass::Quad = registerModule(std::make_unique<DeclaredModule(quad)>("@b","Quad"));
	ModuleClass::Circle = registerModule(std::make_unique<DeclaredModule(circle)>("@o","Circle"));
	ModuleClass::Label = registerModule(std::make_unique<DeclaredModule(label)>("@L","Label"));
	ModuleClass::IncWidth = registerModule(std::make_unique<DeclaredModule(incWidth)>("_","IncWidth"));
	ModuleClass::DecWidth = registerModule(std::make_unique<DeclaredModule(decWidth)>("!","DecWidth"));
	ModuleClass::SetWidth = registerModule(std::make_unique<DeclaredModule(setWidth)>("SetWidth"));
	ModuleClass::IncColor = registerModule(std::make_unique<DeclaredModule(incColor)>(";","IncColor"));
	ModuleClass::DecColor = registerModule(std::make_unique<DeclaredModule(decColor)>(",","DecColor"));
    ModuleClass::SetColor = registerModule(std::make_unique<DeclaredModule(setColor)>("SetColor"));
    ModuleClass::InterpolateColors = registerModule(std::make_unique<DeclaredModule(interpolateColors)>("InterpolateColors"));
    ModuleClass::TextureBaseColor = registerModule(std::make_unique<DeclaredModule(textureBaseColor)>("TextureBaseColor"));
    ModuleClass::InterpolateTextureBaseColors = registerModule(std::make_unique<DeclaredModule(interpolateTextureBaseColors)>("InterpolateTextureBaseColors"));
	ModuleClass::DivScale = registerModule(std::make_unique<DeclaredModule(divScale)>("@Dd","DivScale"));
	ModuleClass::MultScale = registerModule(std::make_unique<DeclaredModule(multScale)>("@Di","MultScale"));
	ModuleClass::SetScale = registerModule(std::make_unique<DeclaredModule(scale)>("@D","SetScale"));
	ModuleClass::Surface = registerModule(std::make_unique<DeclaredModule(surface)>("surface"));
	ModuleClass::CpfgSurface = registerModule(std::make_unique<DeclaredModule(surface)>("~"));
	ModuleClass::PglShape = registerModule(std::make_unique<DeclaredModule(pglshape)>("@g","PglShape"));
    ModuleClass::Frame = registerModule(std::make_unique<DeclaredModule(Frame)>("Frame"));
    ModuleClass::Arrow = registerModule(std::make_unique<DeclaredModule(Arrow)>("Arrow"));
	ModuleClass::Elasticity = registerModule(std::make_unique<DeclaredModule(elasticity)>("@Ts","Elasticity"));
	ModuleClass::ElasticityPerLengthUnit = registerModule(std::make_unique<DeclaredModule(elasticityPerLengthUnit)>("@Te","ElasticityPerLengthUnit"));
	ModuleClass::Tropism = registerModule(std::make_unique<DeclaredModule(tropism)>("@Tp","Tropism"));
	ModuleClass::SetContour = registerModule(std::make_unique<DeclaredModule(setcontour)>("SetContour"));
	ModuleClass::SectionResolution = registerModule(std::make_unique<DeclaredModule(sectionResolution)>("SectionResolution"));
	ModuleClass::SetGuide = registerModule(std::make_unique<DeclaredModule(setguide)>("SetGuide"));
	ModuleClass::EndGuide = registerModule(std::make_unique<DeclaredModule(endguide)>("EndGuide"));
	ModuleClass::Sweep = registerModule(std::make_unique<DeclaredModule(sweep)>("Sweep"));
	ModuleClass::PositionOnGuide = registerModule(std::make_unique<DeclaredModule(positiononguide)>("PositionOnGuide"));
	ModuleClass::TextureScale = registerModule(std::make_unique<DeclaredModule(TextureScale)>("TextureScale"));
	ModuleClass::TextureUScale = registerModule(std::make_unique<DeclaredModule(TextureUScale)>("TextureUScale"));
	ModuleClass::TextureVScale = registerModule(std::make_unique<DeclaredModule(TextureVScale)>("TextureVScale","TextureVCoeff"));
	ModuleClass::TextureTranslation = registerModule(std::make_unique<DeclaredModule(TextureTranslation)>("TextureTranslation"));
	ModuleClass::TextureRotation = registerModule(std::make_unique<DeclaredModule(TextureRotation)>("TextureRotation"));
	ModuleClass::TextureTransformation = registerModule(std::make_unique<DeclaredModule(TextureTransformation)>("TextureTransformation"));
	ModuleClass::LeftReflection = registerModule(std::make_unique<DeclaredModule(leftReflection)>("LeftReflection"));
  ModuleClass::UpReflection = registerModule(std::make_unique<DeclaredModule(upReflection)>("UpReflection"));
  ModuleClass::HeadingReflection = registerModule(std::make_unique<DeclaredModule(headingReflection)>("HeadingReflection"));
  ModuleClass::StartScreenProjection = registerModule(std::make_unique<DeclaredModule(startScreenProjection)>("@2D","StartScreenProjection"));
  ModuleClass::EndScreenProjection = registerModule(std::make_unique<DeclaredModule(endScreenProjection)>("@3D","EndScreenProjection"));

	ModuleClass::GetIterator = registerModule(std::make_unique<TurtleModule>("?I","GetIterator","Request an iterator over the current Lstring.",ModuleClass::ePatternMatching));
	ModuleClass::GetModule = registerModule(std::make_unique<TurtleModule>("$","GetModule","Request a module of the current Lstring.",ModuleClass::ePatternMatching));
	ModuleClass::New = registerModule(std::make_unique<TurtleModule>("new","newmodule","Create a new module whose name is given by first argument.",ModuleClass::eStringManipulation));
}

void clearModuleClasses()
{
    turtleModules.clear();
    ModuleClass::getPredefinedClasses().clear();
#define LPY_CLEAR_PREDEFINED(Name) ModuleClass::Name.reset();
    PREDEFINED_MODULE_APPLY(LPY_CLEAR_PREDEFINED)
#undef LPY_CLEAR_PREDEFINED
    ModuleClassTable::get().clear();
}

void TurtleArguments::setVector(const TOOLS(Vector3)& vector)
{
    writeTurtleVector(size(), vector,
        [this](const TOOLS(Vector3)& value) { appendQueryVector(value); },
        [this](const TOOLS(Vector3)& value) { return tryWriteQueryVector(0, value); },
        [this](std::size_t index, real_t value) { writeQueryScalar(index, value); });
}

void TurtleArguments::setFrame(const TOOLS(Vector3)& position, const TOOLS(Vector3)& heading,
                               const TOOLS(Vector3)& up, const TOOLS(Vector3)& left)
{
    writeTurtleFrame(size(), position, heading, up, left,
        [this](std::size_t index, const TOOLS(Vector3)& value) { replaceQueryVector(index, value); },
        [this](const TOOLS(Vector3)& value) { appendQueryVector(value); });
}

void TurtleArguments::appendQueryVector(const TOOLS(Vector3)&)
{
    unsupportedQueryWrite();
}

void TurtleArguments::writeQueryScalar(std::size_t, real_t)
{
    unsupportedQueryWrite();
}

void TurtleArguments::replaceQueryVector(std::size_t, const TOOLS(Vector3)&)
{
    unsupportedQueryWrite();
}

void TurtleArguments::warning(const std::string& message) const
{
    std::clog << message << '\n';
}

void TurtleArguments::error(const std::string& message) const
{
    throw std::invalid_argument(message);
}

void TurtleArguments::unsupportedQueryWrite() const
{
    const auto message = "Turtle query '" + name() + "' requires a writable argument adapter";
    error(message);
    throw std::invalid_argument(message);
}

void TurtleArguments::invalidArgument(std::size_t index, const char* expected, bool missing) const
{
    const auto message = std::string(missing ? "Missing" : "Invalid") + " parameter " + std::to_string(index + 1) +
                         " in turtle module '" + name() + "': expected " + expected;
    error(message);
    throw std::invalid_argument(message);
}

void interpretModule(TurtleArguments& arguments, PGL::Turtle& turtle)
{
    const auto found = turtleModules.find(&arguments.type());
    if (found != turtleModules.end()) found->second->interpret(arguments, turtle);
}

std::string helpTurtle(const std::string& command){
  core::ModuleClassPtr m = core::ModuleClassTable::get().find(command);
  if (m) return m->getDocumentation();
  else return "";
}

/*---------------------------------------------------------------------------*/

inline bool cmp_modclass(const core::ModuleClassPtr& a, const core::ModuleClassPtr& b)
{  return a->getCategory() < b->getCategory(); }

std::string helpTurtle() {
    std::stringstream stream;
	core::ModuleClassList pf = core::ModuleClass::getPredefinedClasses();
	stable_sort(pf.begin(),pf.end(),cmp_modclass);
	core::ModuleClass::eCategory pcat = core::ModuleClass::eNone;
	for(core::ModuleClassList::const_iterator it = pf.begin(); it != pf.end(); ++it)
	{
	  const core::ModuleClassPtr& m = *it;
	  // if (m == ModuleClass::None) continue;
	  core::ModuleClass::eCategory ccat = m->getCategory();
	  if(ccat != pcat){
		  stream << core::ModuleClass::getCategoryName(ccat) << std::endl;
		  pcat = ccat;
	  }
	  stream << m->name;
	  if (!m->aliases.empty()){
		  stream << " ( ";
		  for(std::vector<std::string>::const_iterator ita = m->aliases.begin();
			  ita != m->aliases.end(); ++ita){
			if (ita != m->aliases.begin()) stream << ", ";
			stream << *ita;
		  }
		  stream << " )";
	  }
	  stream << " : "<< m->getDocumentation() << std::endl;
	}
	return stream.str();
}


/*---------------------------------------------------------------------------*/

} // namespace lpy::core::render
