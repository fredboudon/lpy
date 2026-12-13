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

#pragma once

#include "axialtree_manip.h"
#include <climits>
#include <deque>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace lpy::core {

/*---------------------------------------------------------------------------*/

template<class Module, class IndexError = std::out_of_range>
class AxialSequence {

public:
  /// The type of element contained in the axialtree.
  typedef Module element_type;
  using value_type = Module;
  typedef Module ModuleType;

  /// The type of the module container
  typedef std::deque<element_type> ModuleList;

  /// An iterator used to iterate through an AxialSequence.
  typedef typename ModuleList::iterator iterator;

  /// A const iterator used to iterate through an AxialSequence.
  typedef typename ModuleList::const_iterator const_iterator;

  /// An iterator used to iterate through an AxialSequence.
  typedef typename ModuleList::reverse_iterator reverse_iterator;

  /// A const iterator used to iterate through an AxialSequence.
  typedef typename ModuleList::const_reverse_iterator const_reverse_iterator;

  /// The type of this Lstring
  typedef AxialSequence AbstractLStringType;

  /// An iterator map
  using IteratorMap = core::AxialIteratorMap<const_iterator>;

private:
  std::shared_ptr<ModuleList> data_;
  std::weak_ptr<ModuleList> views_;

  std::shared_ptr<ModuleList> copyStorage() const {
    return !views_.expired() ? std::make_shared<ModuleList>(*data_) : data_;
  }

protected:
  const ModuleList& __conststring() const { return *data_; }
  const ModuleList& __string() const { return *data_; }
  ModuleList& __string() {
    if (!data_.unique()) { data_ = std::make_shared<ModuleList>(*data_); views_.reset(); }
    return *data_;
  }
  void resetString() { views_.reset(); data_ = std::make_shared<ModuleList>(); }

public:
  AxialSequence() : data_(std::make_shared<ModuleList>()) {}
  explicit AxialSequence(const Module& module) : data_(std::make_shared<ModuleList>(1, module)) {}
  AxialSequence(std::initializer_list<Module> modules) : data_(std::make_shared<ModuleList>(modules)) {}
  AxialSequence(const AxialSequence& other) : data_(other.copyStorage()) {}
  AxialSequence& operator=(const AxialSequence& other) {
    if (this != &other) { data_ = other.copyStorage(); views_.reset(); }
    return *this;
  }

  void swap(AxialSequence& other) noexcept {
    data_.swap(other.data_);
    views_.swap(other.views_);
  }

  // Mutable views share a stable block. Structural writes detach from live views.
  std::shared_ptr<ModuleList> borrowModules() {
    if (auto views = views_.lock()) return views;
    __string();
    // A separate ownership group tracks views independently of ordinary tree copies.
    auto owner = std::make_shared<std::shared_ptr<ModuleList>>(data_);
    std::shared_ptr<ModuleList> views(owner, data_.get());
    views_ = views;
    return views;
  }

  std::shared_ptr<Module> borrowModule(int index) {
    auto position = getValidIndex(index);
    auto storage = borrowModules();
    return {storage, &(*storage)[position]};
  }

  template<class Iterator>
  AxialSequence(Iterator first, Iterator last) : data_(std::make_shared<ModuleList>(first, last)) {}

  /// Returns an iterator at the beginning of \e self.
  inline iterator begin() { return __string().begin(); }

  /// Returns an iterator at the beginning of \e self.
  inline const_iterator begin() const { return __conststring().begin(); }

  /// Returns an iterator at the beginning of \e self.
  inline const_iterator const_begin() const { return __conststring().begin(); }

  /// Returns an iterator at the end of \e self.
  inline iterator end() { return __string().end(); }

  /// Returns a const iterator at the end of \e self.
  inline const_iterator end() const { return __conststring().end(); }

  /// Returns a const iterator at the end of \e self.
  inline const_iterator const_end() const { return __conststring().end(); }

  inline bool isEnd(const_iterator it) const
  { return (const_end() == it); }

  inline bool isBegin(const_iterator it) const
  { return (const_begin() == it); }

  /// Returns an iterator at the beginning of \e self.
  inline reverse_iterator rbegin() { return __string().rbegin(); }

  /// Returns an iterator at the beginning of \e self.
  inline const_reverse_iterator rbegin() const { return __conststring().rbegin(); }

  /// Returns an iterator at the beginning of \e self.
  inline const_reverse_iterator const_rbegin() const { return __conststring().rbegin(); }
  inline const_reverse_iterator crbegin() const { return const_rbegin(); }

  /// Returns an iterator at the end of \e self.
  inline reverse_iterator rend() { return __string().rend(); }

  /// Returns a const iterator at the end of \e self.
  inline const_reverse_iterator rend() const { return __conststring().rend(); }

  /// Returns a const iterator at the end of \e self.
  inline const_reverse_iterator const_rend() const { return __conststring().rend(); }
  inline const_reverse_iterator crend() const { return const_rend(); }

  inline bool isReverseEnd(const_reverse_iterator it) const
  { return (const_rend() == it); }

  inline bool isReverseBegin(const_reverse_iterator it) const
  { return (const_rbegin() == it); }

  inline void append(const Module& m)
  {  __string().push_back(m); }

  inline void append(const AxialSequence& s)
  { insertTree(size(), s); }

  inline void prepend(const Module& m)
  { __string().insert(begin(),m); }

  inline void prepend(const AxialSequence& s)
  { insertTree(0, s); }

  template<class StringType>
  inline AxialSequence operator+=(const StringType& s)
  {  append(s); return *this; }

  inline void mult(int i) {
    if (i < 1) { clear(); return; }
    if (i == 1) return;
    const AxialSequence pattern(*this);
    auto& modules = __string();
    for (int j = 1; j < i; ++j)
      modules.insert(modules.cend(), pattern.cbegin(), pattern.cend());
  }

  inline AbstractLStringType& operator*=(int i)
  { mult(i); return *this; }

  inline const Module& operator[](size_t i) const
  { return __conststring()[i]; }

  inline Module& operator[](size_t i)
  { return __string()[i]; }

  inline const Module& getAt(size_t i) const
  {  return __conststring()[i]; }

  inline Module& getAt(size_t i)
  {  return __string()[i]; }

  inline const Module& getItemAt(int i) const
  { return __conststring()[getValidIndex(i)]; }

  template<class StringType>
  inline StringType getRange(size_t ri, size_t rj) const
  {
    const_iterator beg, end;
    getValidIterators(ri, rj, beg, end);
	//size_t ri, rj; getValidIndices(i,j,ri,rj) ;
    // printf("%i %i\n",ri,rj);
	return StringType(beg,end);
  }

  inline void setAt(size_t i, const Module& m)
  {  __string()[i] = m; }

  inline void setItemAt(int i, const Module& m)
  {  __string()[getValidIndex(i)] = m;   }

  inline void insertItemAt(int i, const Module& m)
  {
    size_t len = size();
    if( i < 0 ) i+=len;
    if (i < 0  || i >= len) throw IndexError("index out of range");
    if( i == len) __string().push_back(m);
    else __string().insert(begin()+i,m);
  }

  inline void insertItemAt(int i, const AxialSequence& s)
  {
    size_t len = size();
    if( i < 0 ) i+=len;
    if (i < 0  || i >= len) throw IndexError("index out of range");
    insertTree(i, s);
  }

  inline void insertAt(size_t i, const Module& m)
  {  __string().insert(begin()+i,m); }

  inline void insertAt(size_t i, const AxialSequence& m)
  { insertTree(i, m); }

  inline void insertAt(iterator pos, const_iterator _beg, const_iterator _end)
  { insert(pos, _beg, _end); }

  inline void push_back(const_iterator _beg, const_iterator _end)
  {  __string().insert(end(),_beg,_end);  }

  inline void push_back(const_iterator pos)
  { __string().push_back(*pos); }

  inline void push_front(const_iterator _beg, const_iterator _end)
  {  __string().insert(begin(),_beg,_end);  }

  inline void push_front(const_iterator pos)
  {  __string().insert(begin(),pos,pos+1);  }

  void push_back(const Module& module) { __string().push_back(module); }
  void push_back(Module&& module) { __string().push_back(std::move(module)); }
  void push_front(const Module& module) { __string().push_front(module); }
  auto cbegin() const { return const_begin(); }
  auto cend() const { return const_end(); }
  const Module& front() const { return first(); }
  Module& front() { return first(); }
  const Module& back() const { return last(); }
  Module& back() { return last(); }

  template<class Iterator>
  void insert(const_iterator position, Iterator first, Iterator last) {
    const auto offset = position - cbegin();
    auto& modules = __string();
    modules.insert(modules.cbegin() + offset, first, last);
  }

  void erase(const_iterator position) {
    const auto offset = position - cbegin();
    auto& modules = __string();
    modules.erase(modules.cbegin() + offset);
  }

private:
  void insertTree(std::size_t offset, const AxialSequence& source) {
    // Keep the source range alive if insertion detaches this tree or appends it to itself.
    const auto sourceData = source.data_;
    auto& modules = __string();
    modules.insert(modules.cbegin() + offset, sourceData->cbegin(), sourceData->cend());
  }

public:

  inline void removeItemAt(int i)
  { __string().erase(begin()+getValidIndex(i)); }

  inline void removeRange(int i, int j)
  {
	size_t ri, rj; getValidIndices(i,j,ri,rj) ;
	__string().erase(begin()+ri,begin()+rj);
  }

  inline bool empty() const { return __conststring().empty(); }
  inline size_t size() const { return __conststring().size(); }

  inline size_t capacity() { return size(); /*__conststring().capacity();*/ }
  inline void reserve(size_t s) { /*__string().reserve(s);*/ }

  inline void clear() { resetString(); }

  template<class Equal /*= std::equal_to<Module>*/ >
  size_t count(const Module& module) const {
    Equal eq;
	size_t c = 0;
	for(const_iterator _it = const_begin(); _it != const_end(); _it++)
		 if (eq(_it,module)) c++;
    return c;
  }

  template<class Equal /*= std::equal_to<Module>*/ >
  void replace(const Module& i, const Module& j) const {
    Equal eq;
	const_iterator _it = const_begin();
	while(!isEnd(_it)){
		if(eq(i,_it)) { *_it = j; }
		++_it;
	}
  }

  template<class Equal /*= std::equal_to<Module>*/ >
  void replace(const Module& i, const AbstractLStringType& j) const {
    if(j.empty()) return;
    Equal eq;
	const_iterator _it = const_begin();
	while(!isEnd(_it)){
		if(eq(i,_it)) { *_it = j[0]; insertAt(_it+1,j.const_begin()+1,j.const_end()); }
		++_it;
	}
  }

  // AbstractLStringType replace(const AbstractLStringType&, const AbstractLStringType&) const;

  template<class Filter = const core::ModuleFilter*>
  inline std::vector<const_iterator> roots(const Filter& filter = Filter{}) const
  {  return lpy::core::roots(const_begin(), const_end(), filter); }

  template<class Filter = const core::ModuleFilter*>
  inline const_iterator parent(const_iterator pos, const Filter& filter = Filter{}) const
  { return lpy::core::parent(pos, const_begin(), const_end(), filter);}

  template<class Filter = const core::ModuleFilter*>
  inline std::vector<const_iterator> children(const_iterator pos, const Filter& filter = Filter{}) const
  { return lpy::core::children(pos, const_end(), filter); }

  template<class Filter = const core::ModuleFilter*>
  inline std::vector<const_iterator> lateral_children(const_iterator pos, const Filter& filter = Filter{}) const
  { return lpy::core::lateral_children(pos, const_end(), filter); }

  template<class Filter = const core::ModuleFilter*>
  inline const_iterator direct_child(const_iterator pos, const Filter& filter = Filter{}) const
  { return lpy::core::direct_child(pos, const_end(), filter); }

  template<class Filter = const core::ModuleFilter*>
  inline const_iterator complex(const_iterator pos, int scale, const Filter& filter = Filter{}) const
  {  return lpy::core::complex(pos, scale, const_begin(), const_end(), filter); }

  template<class Filter = const core::ModuleFilter*>
  inline const_iterator complex(const_iterator pos, const Filter& filter = Filter{}) const
  { return lpy::core::complex(pos, up_scale(pos->scale()), const_begin(), const_end(), filter); }

  template<class Filter = const core::ModuleFilter*>
  inline std::vector<const_iterator> components(const_iterator pos, const Filter& filter = Filter{}) const
  { return lpy::core::components(pos, const_end(), filter); }

  template<class Filter = const core::ModuleFilter*>
  inline std::vector<const_iterator> components_at_scale(const_iterator pos, int scale, const Filter& filter = Filter{}) const
  { return lpy::core::components_at_scale(pos, scale, const_end(), filter); }

  //!  Return iterator on endBracket ']' or end of string. If pos is on a '[', startingBeforePos allows to say if search should start from just before the '[' or after.
  inline const_iterator endBracket(const_iterator pos, bool startingBeforePos = false) const
  { return lpy::core::endBracket(pos, const_end(), startingBeforePos); }

  //!  Return iterator on beginBracket '[' or begin of string. If pos is on a ']', startingAfterPos allows to say if search should start from just after the ']' or after.
  inline const_iterator beginBracket(const_iterator pos, bool startingAfterPos = false) const
  { return lpy::core::beginBracket(pos, const_begin(), const_end(), startingAfterPos); }

  inline bool wellBracketed() const
  { return lpy::core::wellBracketed(const_begin(), const_end()); }

  bool isAPath() const
  {
    for(const_iterator pos = const_begin(); !isEnd(pos); ++pos)
	   if(pos->isBracket()) return false;
    return true;
  }

  bool hasRequestModule() const
  {
    const_iterator pos = const_begin();
    while(!isEnd(pos)){
      if(pos->isRequest())  return true;
	  ++pos;
    }
    return false;
  }

  inline size_t pos(const_iterator it) const
  { return std::distance(const_begin(),it);  }

  inline bool operator!=(const AbstractLStringType& other) const { return !operator==(other); }
  bool operator==(const AbstractLStringType& other) const
  {
    return data_ == other.data_ || __conststring() == other.__conststring();
  }

  inline const Module& first() const { return __conststring().front(); }
  inline Module& first() { return __string().front(); }

  inline const Module& last() const { return __conststring().back(); }
  inline Module& last() { return __string().back(); }

protected:
	 inline size_t getValidIndex(int i) const {
		size_t s = size();
		if( i < 0 ) i += s;
		if (i < 0  || i >= s) throw IndexError("index out of range");
		return (size_t)i;
	 }

     inline void getValidIndices(int i, int j, size_t& resi, size_t& resj) const {
        size_t s = size();
        if( i < 0 ) i += s;
        if( j < 0 ) j += s;
        if( j > s ) j = s;
        if (i < 0  || i >= s || j < i) throw IndexError("index out of range");
        resi =(size_t)i;
        resj =(size_t)j;
     }

     inline void getValidIndices(size_t& resi, size_t& resj) const {
        if (resj == std::string::npos) resj = size();
     }

	 inline void getValidIterators(int i, int j, const_iterator& resi, const_iterator& resj) const {
		size_t s = size();
		if( i < 0 ) i += s;
		if( j < 0 ) j += s;
	    if( j > s ) j = s;
		if (i < 0  || i >= s || j < i) throw IndexError("index out of range");
		resi =const_begin()+i;
		resj =const_begin()+j;
	 }

     inline void getValidIterators(size_t i, size_t j, const_iterator& resi, const_iterator& resj) const {
        resi =const_begin()+i;
        if (j == LONG_MAX) {
            resj = const_end();
        }
        else {
            resj =const_begin()+j;
        }
     }
};

/*---------------------------------------------------------------------------*/

} // namespace core
