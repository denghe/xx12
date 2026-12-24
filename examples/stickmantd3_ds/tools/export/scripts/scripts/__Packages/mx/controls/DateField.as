class mx.controls.DateField extends mx.controls.ComboBase
{
   var __dateFormatter;
   var __height;
   var __pullDown;
   var _parent;
   var boundingBox;
   var dispatchEvent;
   var downArrow_mc;
   var height;
   var localToGlobal;
   var owner;
   var tabEnabled;
   var text_mc;
   var width;
   static var symbolName = "DateField";
   static var symbolOwner = mx.controls.DateField;
   var className = "DateField";
   static var version = "2.0.2.127";
   var _showingPullDown = false;
   var initializing = true;
   var __enabled = true;
   var pullDownExists = false;
   var bInKeyDown = false;
   var propTempStore = undefined;
   var openPos = 0;
   var clipParameters = {showToday:1,firstDayOfWeek:1,monthNames:1,dayNames:1,disabledDays:1};
   static var mergedClipParameters = mx.core.UIObject.mergeClipParameters(mx.controls.DateField.prototype.clipParameters,UIComponent.prototype.clipParameters);
   function DateField()
   {
      super();
   }
   function init()
   {
      super.init();
      this.__height = 22;
      this.boundingBox._visible = false;
      this.downArrowUpName = "openDateUp";
      this.downArrowDownName = "openDateDown";
      this.downArrowOverName = "openDateOver";
      this.downArrowDisabledName = "openDateDisabled";
   }
   function createChildren()
   {
      super.createChildren();
      this.editable = this.editable;
      this.text_mc.text = "";
      this.tabEnabled = false;
      this.initializing = false;
   }
   function onKillFocus(n)
   {
      super.onKillFocus();
   }
   function getPullDown()
   {
      if(this.initializing || !this.__enabled)
      {
         return undefined;
      }
      var _loc3_;
      if(!this.hasPullDown())
      {
         _loc3_ = new Object();
         _loc3_.styleName = this;
         _loc3_._visible = false;
         this.__pullDown = mx.managers.PopUpManager.createPopUp(this,mx.controls.DateChooser,false,_loc3_,true);
         this.__pullDown.owner = this;
         this.__pullDown.changeHandler = this._changeHandler;
         this.__pullDown.scrollHandler = this._scrollHandler;
         this.__pullDown.itemRollOverHandler = this._itemRollOverHandler;
         this.__pullDown.itemRollOutHandler = this._itemRollOutHandler;
         this.__pullDown.resizeHandler = this._resizeHandler;
         this.__pullDown.mouseDownOutsideHandler = function(eventObj)
         {
            var _loc3_ = this.owner;
            var _loc2_ = new Object();
            _loc2_.x = _loc3_._root._xmouse;
            _loc2_.y = _loc3_._root._ymouse;
            _loc3_._root.localToGlobal(_loc2_);
            if(!_loc3_.hitTest(_loc2_.x,_loc2_.y,false))
            {
               if(!this.owner.downArrow_mc.hitTest(_loc2_.x,_loc2_.y,false))
               {
                  this.owner.displayPullDown(false);
               }
            }
         };
         for(var _loc4_ in this.propTempStore)
         {
            this.__pullDown[_loc4_] = this.propTempStore[_loc4_];
         }
         delete this.propTempStore;
         this.pullDownExists = true;
      }
      return this.__pullDown;
   }
   function setSize(w, h, noEvent)
   {
      super.setSize(w,this.__height,noEvent);
   }
   function getPropTempStore()
   {
      if(this.propTempStore == undefined)
      {
         this.propTempStore = new Object();
      }
      return true;
   }
   function getDateFormatter()
   {
      return this.__dateFormatter;
   }
   function get dateFormatter()
   {
      return this.getDateFormatter();
   }
   function set dateFormatter(f)
   {
      this.__dateFormatter = f;
   }
   function get pullDown()
   {
      return this.getPullDown();
   }
   function open()
   {
      this.displayPullDown(true);
   }
   function close()
   {
      this.displayPullDown(false);
   }
   function hasPullDown()
   {
      return this.__pullDown != undefined && this.__pullDown.valueOf() != undefined;
   }
   function displayPullDown(show)
   {
      if(show == this._showingPullDown)
      {
         return undefined;
      }
      var _loc3_ = new Object();
      var _loc9_ = new Date();
      _loc3_.x = this.width - this.downArrow_mc.width;
      _loc3_.y = 0;
      this.localToGlobal(_loc3_);
      var _loc10_ = this;
      _loc10_._root.globalToLocal(_loc3_);
      var _loc4_;
      var _loc8_;
      var _loc6_;
      var _loc5_;
      if(show)
      {
         this.getPullDown();
         _loc4_ = this.__pullDown;
         _loc8_ = this.__pullDown.selectedDate == undefined ? undefined : this.__pullDown.selectedDate;
         if(_loc8_ != undefined)
         {
            this.__pullDown.displayedMonth = _loc8_.getMonth();
            this.__pullDown.displayedYear = _loc8_.getFullYear();
         }
         else
         {
            this.__pullDown.displayedMonth = _loc9_.getMonth();
            this.__pullDown.displayedYear = _loc9_.getFullYear();
         }
         _loc4_.isPressed = true;
         _loc4_.visible = show;
         _loc6_ = _loc3_.x;
         _loc5_ = _loc3_.y;
         if(Stage.width > _loc4_.width + _loc3_.x && Stage.height < _loc4_.height + _loc3_.y)
         {
            _loc6_ = _loc3_.x;
            _loc5_ = _loc3_.y - _loc4_.height + this.height;
            this.openPos = 1;
         }
         else if(Stage.width < _loc4_.width + _loc3_.x && Stage.height < _loc4_.height + _loc3_.y)
         {
            _loc6_ = _loc3_.x - _loc4_.width + this.downArrow_mc.width;
            _loc5_ = _loc3_.y - _loc4_.height;
            this.openPos = 2;
         }
         else if(Stage.width < _loc4_.width + _loc3_.x && Stage.height > _loc4_.height + _loc3_.y)
         {
            _loc6_ = _loc3_.x - _loc4_.width + this.downArrow_mc.width;
            _loc5_ = _loc3_.y + this.height;
            this.openPos = 3;
         }
         else
         {
            this.downArrow_mc.enabled = false;
            this.openPos = 0;
         }
         _loc4_.move(_loc6_,_loc5_);
      }
      else if(this.downArrow_mc.hitTest(_root._xmouse,_root._ymouse,false) && this.openPos != 0)
      {
         this.__pullDown.visible = false;
      }
      else
      {
         this.__pullDown.visible = false;
         this.downArrow_mc.enabled = true;
      }
      this._showingPullDown = show;
      this.dispatchEvent({type:(!show ? "close" : "open"),target:this});
   }
   function get scaleY()
   {
      return undefined;
   }
   function set scaleY(n)
   {
      return undefined;
   }
   function get showToday()
   {
      if(this.__enabled)
      {
         if(!this.pullDownExists && this.getPropTempStore())
         {
            return this.propTempStore.showToday;
         }
         return this.__pullDown.showToday;
      }
   }
   function set showToday(n)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists && this.getPropTempStore())
      {
         this.propTempStore.showToday = n;
      }
      else
      {
         this.__pullDown.showToday = n;
      }
   }
   function get enabled()
   {
      return this.getEnabled();
   }
   function getEnabled()
   {
      return this.__enabled;
   }
   function set enabled(b)
   {
      this.setEnabled(b);
   }
   function setEnabled(b)
   {
      if(b == this.__enabled)
      {
         return undefined;
      }
      this.__enabled = b;
      super.setEnabled(b);
   }
   function get firstDayOfWeek()
   {
      if(this.__enabled)
      {
         if(!this.pullDownExists && this.getPropTempStore())
         {
            return this.propTempStore.firstDayOfWeek;
         }
         return this.__pullDown.firstDayOfWeek;
      }
   }
   function set firstDayOfWeek(n)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists && this.getPropTempStore())
      {
         this.propTempStore.firstDayOfWeek = n;
      }
      else
      {
         this.__pullDown.firstDayOfWeek = n;
      }
   }
   function get displayedMonth()
   {
      if(this.__enabled)
      {
         return this.pullDown.displayedMonth;
      }
   }
   function set displayedMonth(m)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists)
      {
         this.propTempStore.displayedMonth = m;
      }
      else if(this.pullDown.selectedDate == undefined)
      {
         this.pullDown.displayedMonth = m;
      }
   }
   function get displayedYear()
   {
      if(this.__enabled)
      {
         return this.pullDown.displayedYear;
      }
   }
   function set displayedYear(y)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists)
      {
         this.propTempStore.displayedYear = y;
      }
      else if(this.pullDown.selectedDate == undefined)
      {
         this.pullDown.displayedYear = y;
      }
   }
   function get dayNames()
   {
      if(this.__enabled)
      {
         if(!this.pullDownExists && this.getPropTempStore())
         {
            return this.propTempStore.dayNames;
         }
         return this.__pullDown.dayNames;
      }
   }
   function set dayNames(d)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists && this.getPropTempStore())
      {
         this.propTempStore.dayNames = d;
      }
      else
      {
         this.__pullDown.dayNames = d;
      }
   }
   function get disabledDays()
   {
      if(this.__enabled)
      {
         if(!this.pullDownExists && this.getPropTempStore())
         {
            return this.propTempStore.disabledDays;
         }
         return this.__pullDown.disabledDays;
      }
   }
   function set disabledDays(dd)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists && this.getPropTempStore())
      {
         this.propTempStore.disabledDays = dd;
      }
      else
      {
         this.__pullDown.disabledDays = dd;
         this.checkSelectedDate();
      }
   }
   function get selectableRange()
   {
      if(this.__enabled)
      {
         return this.pullDown.selectableRange;
      }
   }
   function set selectableRange(sRange)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists)
      {
         this.propTempStore.selectableRange = sRange;
      }
      else
      {
         this.pullDown.selectableRange = sRange;
         this.checkSelectedDate();
      }
   }
   function get disabledRanges()
   {
      if(this.__enabled)
      {
         return this.pullDown.disabledRanges;
      }
   }
   function set disabledRanges(r)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists)
      {
         this.propTempStore.disabledRanges = r.slice(0);
      }
      else
      {
         this.pullDown.disabledRanges = r.slice(0);
         this.checkSelectedDate();
      }
   }
   function get selectedDate()
   {
      if(this.__enabled)
      {
         return this.pullDown.selectedDate;
      }
   }
   function set selectedDate(s)
   {
      if(!this.__enabled)
      {
         return;
      }
      this.pullDown.selectedDate = s;
      this.dateFiller(this.pullDown.selectedDate);
   }
   function get monthNames()
   {
      if(this.__enabled)
      {
         if(!this.pullDownExists && this.getPropTempStore())
         {
            return this.propTempStore.monthNames;
         }
         return this.__pullDown.monthNames;
      }
   }
   function set monthNames(a)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(!this.pullDownExists && this.getPropTempStore())
      {
         this.propTempStore.monthNames = a.slice(0);
      }
      else
      {
         this.__pullDown.monthNames = a.slice(0);
      }
   }
   function onDownArrow()
   {
      this._parent.displayPullDown(!this._parent._showingPullDown);
   }
   function setStyle(n, val)
   {
      super.setStyle(n,val);
      this.pullDown.setStyle(n,val);
   }
   function onUnload()
   {
      this.__pullDown.removeMovieClip();
   }
   function _resizeHandler()
   {
      var _loc2_ = this.owner;
   }
   function _changeHandler(obj)
   {
      var _loc2_ = this.owner;
      obj.target = _loc2_;
      var _loc3_ = _loc2_.pullDown.selectedDate;
      if(!_loc2_.bInKeyDown)
      {
         _loc2_.displayPullDown(false);
      }
      _loc2_.dispatchEvent(obj);
      _loc2_.dateFiller(_loc3_);
   }
   function dateFiller(d)
   {
      if(this.dateFormatter == undefined)
      {
         if(d != undefined)
         {
            this.text_mc.text = d.getDate() + " " + substring(this.monthNames[d.getMonth()],1,3) + " " + d.getFullYear();
         }
         else
         {
            this.text_mc.text = "";
         }
      }
      else
      {
         this.text_mc.text = d != undefined ? this.dateFormatter(d) : "";
      }
   }
   function checkSelectedDate()
   {
      if(this.pullDown.selectedDate != undefined)
      {
         this.dateFiller(this.pullDown.selectedDate);
      }
      else
      {
         this.dateFiller();
      }
   }
   function _scrollHandler(obj)
   {
      var _loc2_ = this.owner;
      obj.target = _loc2_;
      _loc2_.dispatchEvent(obj);
   }
   function _itemRollOverHandler(obj)
   {
      var _loc2_ = this.owner;
      obj.target = _loc2_;
      _loc2_.dispatchEvent(obj);
   }
   function _itemRollOutHandler(obj)
   {
      var _loc2_ = this.owner;
      obj.target = _loc2_;
      _loc2_.dispatchEvent(obj);
   }
}
