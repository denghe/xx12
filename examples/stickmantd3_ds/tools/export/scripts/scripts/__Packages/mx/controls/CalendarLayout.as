class mx.controls.CalendarLayout extends mx.core.UIComponent
{
   var _parent;
   var _xmouse;
   var _ymouse;
   var boundingBox;
   var createEmptyMovieClip;
   var createLabel;
   var createObject;
   var dayBlock6label0;
   var dayBlock0label0;
   var hitAreaClip;
   var invalidate;
   var onMouseMove;
   var onRelease;
   var onReleaseOutside;
   var onRollOut;
   var onRollOver;
   var rollOverIndicator;
   var selCell;
   var selectedCell;
   var selectedIndicator;
   var selectedLabel;
   var styleName;
   var todayIndicator;
   var todaysLabelReference;
   var useHandCursor;
   static var symbolName = "CalendarLayout";
   static var symbolOwner = mx.controls.CalendarLayout;
   var className = "CalendarLayout";
   var defaultWidth = 205;
   var defaultHeight = 165;
   var dayBlockBaseDepth = 2;
   var showTodayDepth = 200;
   var selectedDateDepth = 198;
   var rollOverDateDepth = 199;
   var labelBaseDepth = 900;
   var backgroundDepth = 1;
   var selRangeMode = 1;
   var disRangeMode = [];
   var _color = {themeColor:1,rollOverColor:1,selectionColor:1,todayColor:1};
   var __showToday = true;
   var __disabledRanges = [];
   var __enabled = true;
   var __firstDayOfWeek = 0;
   var __selectableRange = undefined;
   var __selectedDate = undefined;
   var __displayedMonth = undefined;
   var __displayedYear = undefined;
   var __dayNames = ["S","M","T","W","T","F","S"];
   var __disabledDays = [];
   var __autoScale = true;
   var __cellHeight = 20;
   var __cellWidth = 20;
   var __colMargin = 8;
   var __leftMargin = 8.5;
   var __rightMargin = 8.5;
   var __dayToDateMargin = 5;
   var __dateMargin = 4;
   var __dragSelectMode = false;
   var __defaultCellHeight = mx.controls.CalendarLayout.prototype.__cellHeight;
   var __defaultCellWidth = mx.controls.CalendarLayout.prototype.__cellWidth;
   var __defaultColMargin = mx.controls.CalendarLayout.prototype.__colMargin;
   var __defaultLeftMargin = mx.controls.CalendarLayout.prototype.__leftMargin;
   var __defaultRightMargin = mx.controls.CalendarLayout.prototype.__rightMargin;
   var __defaultDayToDateMargin = mx.controls.CalendarLayout.prototype.__dayToDateMargin;
   var __defaultDateMargin = mx.controls.CalendarLayout.prototype.__dateMargin;
   function CalendarLayout()
   {
      super();
   }
   function init(Void)
   {
      super.init();
      this.tabEnabled = false;
      if(this.__displayedMonth == undefined)
      {
         this.__displayedMonth = new Date().getMonth();
      }
      if(this.__displayedYear == undefined)
      {
         this.__displayedYear = new Date().getFullYear();
      }
      this.boundingBox._visible = false;
   }
   function createChildren()
   {
      var _loc11_ = this._parent.sizeXRatio;
      var _loc12_ = this._parent.sizeYRatio;
      var _loc15_ = this.width * _loc11_;
      var _loc14_ = this.height * _loc12_;
      var _loc4_ = 0;
      var _loc13_ = 0;
      this.__cellHeight *= _loc12_;
      this.__cellWidth *= _loc11_;
      this.__leftMargin *= _loc11_;
      this.__dateMargin *= _loc12_;
      this.__dayToDateMargin *= _loc12_;
      this.__colMargin *= _loc11_;
      var _loc8_ = this.__leftMargin;
      var _loc10_ = this.createEmptyMovieClip("selectedIndicator",this.selectedDateDepth);
      _loc10_.lineStyle(0,39168,30);
      _loc10_.beginFill(65331,100);
      _loc10_.lineTo(this.__cellWidth,0);
      _loc10_.lineTo(this.__cellWidth,this.__cellHeight);
      _loc10_.lineTo(0,this.__cellHeight);
      _loc10_.lineTo(0,0);
      _loc10_.styleName = this.styleName;
      mx.skins.ColoredSkinElement.setColorStyle(_loc10_,"selectionColor");
      _loc10_._visible = false;
      var _loc9_ = this.createEmptyMovieClip("rollOverIndicator",this.rollOverDateDepth);
      _loc9_.lineStyle(0,39168,20);
      _loc9_.beginFill(65280,100);
      _loc9_.lineTo(this.__cellWidth,0);
      _loc9_.lineTo(this.__cellWidth,this.__cellHeight);
      _loc9_.lineTo(0,this.__cellHeight);
      _loc9_.lineTo(0,0);
      _loc9_.styleName = this.styleName;
      mx.skins.ColoredSkinElement.setColorStyle(_loc9_,"rollOverColor");
      _loc9_._visible = false;
      this.createEmptyMovieClip("hitAreaClip",300);
      _loc9_.hitArea = this.hitAreaClip;
      var _loc6_ = 0;
      var _loc5_;
      var _loc2_;
      var _loc7_;
      var _loc3_;
      while(_loc6_ < 7)
      {
         _loc5_ = false;
         _loc2_ = 0;
         while(_loc2_ < 7)
         {
            _loc7_ = "dayBlock" + _loc6_ + "label" + _loc2_;
            _loc3_ = this.createLabel(_loc7_,this.labelBaseDepth++,"");
            _loc3_.selectable = false;
            if(_loc2_ == 0)
            {
               _loc4_ = 0;
               _loc3_.styleName = "WeekDayStyle";
            }
            else if(_loc2_ == 1 && _loc5_ == false)
            {
               _loc4_ = _loc2_ * this.__cellHeight + this.__dayToDateMargin;
               _loc5_ = true;
            }
            else if(_loc2_ > 1 && _loc5_ == true)
            {
               _loc4_ = _loc2_ * this.__cellHeight + _loc2_ * this.__dateMargin;
            }
            _loc3_._width = this.__cellWidth;
            _loc3_._height = this.__cellHeight;
            _loc3_._x = _loc8_;
            _loc3_._y = _loc4_;
            _loc2_ = _loc2_ + 1;
         }
         this["dayBlock" + _loc6_ + "label0"].disabledArray = new Array(7);
         _loc8_ += this.__cellWidth + this.__colMargin;
         _loc6_ = _loc6_ + 1;
      }
      this.useHandCursor = false;
      this.onRelease = this.dayBlockReleaseHandler;
      this.onRollOver = this.dayBlockRollOverHandler;
      this.onRollOut = this.dayBlockRollOutHandler;
      this.onReleaseOutside = this.dayBlockRollOutHandler;
      this.drawDayNames();
      this.setSelectedMonthAndYear();
   }
   function drawDayNames()
   {
      var _loc2_ = 0;
      var _loc3_;
      while(_loc2_ < 7)
      {
         _loc3_ = (_loc2_ + this.__firstDayOfWeek) % 7;
         this["dayBlock" + _loc2_ + "label" + 0].text = this.__dayNames[_loc3_];
         _loc2_ = _loc2_ + 1;
      }
   }
   function dayBlockRollOverHandler()
   {
      this.onMouseMove = this.dayBlockMouseMoveHandler;
   }
   function dayBlockRollOutHandler()
   {
      delete this.onMouseMove;
      this.rollOverIndicator._visible = false;
      if(this.selectedIndicator._x != this.todayIndicator._x || this.selectedIndicator._y != this.todayIndicator._y)
      {
         this.todayIndicator._alpha = 100;
      }
   }
   function dayBlockMouseMoveHandler()
   {
      var _loc5_ = this.dayBlock0label0._x;
      var _loc6_ = this.dayBlock6label0._x;
      var _loc4_ = this.dayBlock6label0._y + this.__cellHeight + this.__dayToDateMargin;
      var _loc7_ = this._parent.sizeXRatio;
      var _loc8_ = this._parent.sizeYRatio;
      if(this._xmouse < _loc5_ && this._xmouse > _loc6_ + this.cellWidth || this._ymouse < _loc4_)
      {
         return undefined;
      }
      var _loc9_;
      var _loc2_ = Math.floor(this._ymouse / (this.__cellHeight + this.__dateMargin));
      var _loc3_ = Math.floor(this._xmouse / (this.__cellWidth + this.__colMargin));
      this.selCell = this["dayBlock" + _loc3_ + "label" + _loc2_];
      if(this["dayBlock" + _loc3_ + "label0"].disabledArray[_loc2_] || _loc2_ == 0)
      {
         return undefined;
      }
      if(this._ymouse >= this.selCell._y && this._ymouse <= this.selCell._y + this.__cellHeight && this._xmouse >= this.selCell._x && this._xmouse <= this.selCell._x + this.__cellWidth)
      {
         this.rollOverIndicator._x = this.selCell._x;
         this.rollOverIndicator._y = this.selCell._y;
         this.rollOverIndicator._visible = true;
         if(this.rollOverIndicator._x == this.todayIndicator._x && this.rollOverIndicator._y == this.todayIndicator._y)
         {
            this.todayIndicator._alpha = 60;
         }
         else if(this.selectedIndicator._x != this.todayIndicator._x || this.selectedIndicator._y != this.todayIndicator._y)
         {
            this.todayIndicator._alpha = 100;
         }
      }
   }
   function dayBlockReleaseHandler()
   {
      var _loc5_ = this.dayBlock0label0._x;
      var _loc6_ = this.dayBlock6label0._x;
      var _loc4_ = this.dayBlock6label0._y + this.__cellHeight + this.__dayToDateMargin;
      var _loc7_ = this._parent.sizeXRatio;
      var _loc8_ = this._parent.sizeYRatio;
      if(this._xmouse < _loc5_ && this._xmouse > _loc6_ + this.__cellWidth || this._ymouse < _loc4_)
      {
         return undefined;
      }
      var _loc2_ = Math.floor(this._ymouse / (this.__cellHeight + this.__dateMargin));
      if(_loc2_ <= 0)
      {
         return undefined;
      }
      var _loc3_ = Math.floor(this._xmouse / (this.__cellWidth + this.__colMargin));
      this.selCell = this["dayBlock" + _loc3_ + "label" + _loc2_];
      if(this["dayBlock" + _loc3_ + "label0"].disabledArray[_loc2_])
      {
         return undefined;
      }
      if(this._ymouse >= this.selCell._y && this._ymouse <= this.selCell._y + this.__cellHeight && this._xmouse >= this.selCell._x && this._xmouse <= this.selCell._x + this.__cellWidth)
      {
         if(this.selectedCell == _loc3_ + "." + _loc2_)
         {
            this.selectedIndicator._visible = false;
            this.selectedCell = undefined;
            this.__selectedDate = undefined;
            this._parent.dispatchChangeEvent();
         }
         else
         {
            this.selectedIndicator._x = this.selCell._x;
            this.selectedIndicator._y = this.selCell._y;
            this.selectedIndicator._visible = true;
            this.selectedCell = _loc3_ + "." + _loc2_;
            this.__selectedDate = new Date(this.__displayedYear,this.__displayedMonth,Number(this.selCell.text));
            this._parent.dispatchChangeEvent();
            if(this.selectedIndicator._x == this.todayIndicator._x && this.selectedIndicator._y == this.todayIndicator._y)
            {
               this.todayIndicator._alpha = 60;
            }
            else
            {
               this.todayIndicator._alpha = 100;
            }
         }
      }
   }
   function setSize(w, h, noEvent)
   {
      var _loc5_;
      var _loc6_;
      var _loc8_;
      var _loc7_;
      var _loc14_;
      var _loc9_;
      var _loc10_;
      var _loc13_ = this._parent;
      var _loc11_ = _loc13_.sizeXRatio;
      var _loc12_ = _loc13_.sizeYRatio;
      var _loc0_;
      if(!this.autoScale)
      {
         if(this.__cellWidth == undefined || this.__cellWidth == NaN || (this.__cellHeight == undefined || this.__cellHeight == NaN) || (this.__leftMargin == undefined || this.__leftMargin == NaN) || (this.__rightMargin == undefined || this.__rightMargin == NaN) || (this.__colMargin == undefined || this.__colMargin == NaN) || (this.__dayToDateMargin == undefined || this.__dayToDateMargin == NaN) || (this.__dateMargin == undefined || this.__dateMargin == NaN))
         {
            _loc5_ = this.__defaultCellHeight;
            _loc6_ = this.__defaultCellWidth;
            _loc8_ = this.__defaultColMargin;
            _loc7_ = this.__defaultLeftMargin;
            _loc14_ = this.__defaultRightMargin;
            _loc9_ = this.__defaultDayToDateMargin;
            _loc10_ = this.__defaultDateMargin;
         }
         else
         {
            _loc5_ = this.__cellHeight;
            _loc6_ = this.__cellWidth;
            _loc8_ = this.__colMargin;
            _loc7_ = this.__leftMargin;
            _loc14_ = this.__rightMargin;
            _loc9_ = this.__dayToDateMargin;
            _loc10_ = this.__dateMargin;
         }
      }
      else
      {
         _loc5_ = this.__cellHeight *= _loc12_;
         _loc6_ = this.__cellWidth *= _loc11_;
         _loc8_ = this.__colMargin *= _loc11_;
         _loc7_ = this.__leftMargin *= _loc11_;
         _loc14_ = this.__rightMargin *= _loc11_;
         _loc9_ = this.__dayToDateMargin *= _loc12_;
         _loc10_ = this.__dateMargin *= _loc12_;
      }
      var _loc3_ = 0;
      var _loc2_;
      var _loc4_;
      while(_loc3_ < 7)
      {
         _loc2_ = 0;
         while(_loc2_ < 7)
         {
            _loc4_ = this["dayBlock" + _loc3_ + "label" + _loc2_];
            _loc4_._width = _loc6_;
            _loc4_._height = _loc5_;
            _loc4_._x = _loc3_ != 0 ? (_loc3_ != 1 ? _loc8_ * _loc3_ + _loc6_ * _loc3_ + _loc7_ : _loc8_ + _loc6_ + _loc7_) : _loc7_;
            _loc4_._y = _loc2_ != 0 ? (_loc2_ != 1 ? _loc2_ * _loc10_ + _loc5_ * _loc2_ : _loc9_ + _loc5_) : 0;
            _loc2_ = _loc2_ + 1;
         }
         _loc3_ = _loc3_ + 1;
      }
      this.todayIndicator._x *= _loc11_;
      this.todayIndicator._y *= _loc12_;
      this.todayIndicator._width = _loc6_;
      this.todayIndicator._height = _loc5_;
      this.selectedIndicator._x *= _loc11_;
      this.selectedIndicator._y *= _loc12_;
      this.selectedIndicator._width = _loc6_;
      this.selectedIndicator._height = _loc5_;
      this.rollOverIndicator._x *= _loc11_;
      this.rollOverIndicator._y *= _loc12_;
      this.rollOverIndicator._width = _loc6_;
      this.rollOverIndicator._height = _loc5_;
   }
   function setStyle(n, val)
   {
      val = val != "" ? val : undefined;
      var _loc6_ = n != "disabledColor" ? false : true;
      var _loc7_ = !_loc6_ ? undefined : val;
      var _loc3_ = 0;
      var _loc2_;
      while(_loc3_ < 7)
      {
         this["dayBlock" + _loc3_ + "label0"][n] = _loc6_ ? undefined : val;
         _loc2_ = 1;
         while(_loc2_ < 7)
         {
            if(this["dayBlock" + _loc3_ + "label" + _loc2_].enabled && !_loc6_)
            {
               this["dayBlock" + _loc3_ + "label" + _loc2_][n] = val;
            }
            else if(!_loc6_)
            {
               this["dayBlock" + _loc3_ + "label" + _loc2_][n] = val;
            }
            else
            {
               this["dayBlock" + _loc3_ + "label" + _loc2_][n] = _loc7_;
            }
            _loc2_ = _loc2_ + 1;
         }
         _loc3_ = _loc3_ + 1;
      }
   }
   function setSelectedMonthAndYear(newMonth, newYear)
   {
      var _loc8_;
      var _loc2_;
      var _loc6_;
      var _loc7_;
      var _loc24_;
      var _loc29_;
      var _loc30_;
      var _loc18_ = false;
      var _loc21_ = false;
      var _loc26_ = this._parent;
      var _loc25_;
      var _loc19_;
      if(newMonth == undefined)
      {
         newMonth = this.__displayedMonth;
      }
      if(newYear == undefined)
      {
         newYear = this.__displayedYear;
      }
      var _loc12_ = this.getOffsetOfMonth(newYear,newMonth);
      var _loc20_ = this.getNumberOfDaysInMonth(newYear,newMonth);
      var _loc22_ = new Date();
      var _loc23_ = _loc22_.getFullYear() == newYear && _loc22_.getMonth() == newMonth;
      var _loc16_ = newMonth == this.__selectedDate.getMonth() && newYear == this.__selectedDate.getFullYear();
      var _loc28_ = newMonth - 1;
      var _loc27_ = new Date(newYear,_loc28_,1);
      _loc8_ = this.getNumberOfDaysInMonth(_loc27_.getFullYear(),_loc27_.getMonth());
      _loc6_ = 1;
      _loc12_ = _loc12_ >= 0 ? _loc12_ : 0;
      _loc2_ = _loc12_ - 1;
      while(_loc2_ >= 0)
      {
         this["dayBlock" + _loc2_ + "label" + _loc6_].text = "";
         this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
         _loc2_ = _loc2_ - 1;
      }
      _loc8_ = 1;
      var _loc4_;
      var _loc3_;
      var _loc13_;
      var _loc9_;
      var _loc14_;
      var _loc5_;
      var _loc10_;
      var _loc11_;
      while(_loc8_ <= _loc20_)
      {
         _loc4_ = new Date(newYear,newMonth,_loc8_);
         _loc7_ = _loc12_ + _loc8_ - 1;
         _loc2_ = _loc7_ % 7;
         _loc6_ = 1 + Math.floor(_loc7_ / 7);
         _loc24_ = this["dayBlock" + _loc2_];
         _loc3_ = this["dayBlock" + _loc2_ + "label" + _loc6_];
         _loc3_.text = _loc8_;
         this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = false;
         _loc3_.enabled = true;
         _loc3_.styleName = undefined;
         if(_loc23_ && _loc4_.getDate() == _loc22_.getDate() && this.__showToday)
         {
            _loc18_ = true;
            if(this.todayIndicator == undefined)
            {
               this.createObject("cal_todayIndicator","todayIndicator",this.showTodayDepth);
               this.todayIndicator._width = _loc3_._width;
               this.todayIndicator._height = _loc3_._height;
               this.todayIndicator.styleName = this.styleName;
               mx.skins.ColoredSkinElement.setColorStyle(this.todayIndicator,"todayColor");
            }
            else
            {
               this.todayIndicator._visible = this.__showToday;
            }
            _loc3_.styleName = "TodayStyle";
            _loc3_.draw();
            this.todayIndicator._y = _loc3_._y;
            this.todayIndicator._x = _loc3_._x;
            this.todaysLabelReference = _loc3_;
         }
         else if(!_loc18_)
         {
            this.todaysLabelReference.styleName = undefined;
            this.todaysLabelReference.draw();
            this.todayIndicator._visible = false;
            _loc3_.styleName = undefined;
         }
         if(_loc4_.getDate() == this.__selectedDate.getDate() && _loc16_ && !_loc21_ && !this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_])
         {
            this.selectedIndicator._x = _loc3_._x;
            this.selectedIndicator._y = _loc3_._y;
            this.selectedIndicator._visible = true;
            this.selectedLabel = _loc3_;
            this.selectedCell = _loc2_ + "." + _loc6_;
            _loc19_ = _loc2_;
            _loc21_ = true;
         }
         else if(!_loc16_)
         {
            this.selectedCell = undefined;
            _loc19_;
            this.selectedIndicator._visible = false;
         }
         if(this.__selectableRange != undefined)
         {
            _loc13_ = this.selRangeMode;
            switch(_loc13_)
            {
               case 1:
                  if(_loc4_ < this.__selectableRange.rangeStart || _loc4_ > this.__selectableRange.rangeEnd)
                  {
                     _loc3_.enabled = false;
                     this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                  }
                  break;
               case 2:
                  if(_loc4_ < this.__selectableRange.rangeStart)
                  {
                     _loc3_.enabled = false;
                     this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                  }
                  break;
               case 3:
                  if(_loc4_ > this.__selectableRange.rangeEnd)
                  {
                     _loc3_.enabled = false;
                     this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                  }
                  break;
               case 4:
                  _loc9_ = _loc4_.getFullYear() + "." + _loc4_.getMonth() + "." + _loc4_.getDate();
                  _loc14_ = this.__selectableRange.getFullYear() + "." + this.__selectableRange.getMonth() + "." + this.__selectableRange.getDate();
                  if(_loc9_ != _loc14_)
                  {
                     _loc3_.enabled = false;
                     this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                  }
            }
         }
         if(this.__disabledRanges.length > 0)
         {
            _loc5_ = 0;
            while(_loc5_ < this.__disabledRanges.length)
            {
               _loc10_ = this.disRangeMode[_loc5_];
               switch(_loc10_)
               {
                  case 1:
                     if(_loc4_ >= this.__disabledRanges[_loc5_].rangeStart && _loc4_ <= this.__disabledRanges[_loc5_].rangeEnd)
                     {
                        _loc3_.enabled = false;
                        this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                     }
                     break;
                  case 2:
                     if(_loc4_ >= this.__disabledRanges[_loc5_].rangeStart)
                     {
                        _loc3_.enabled = false;
                        this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                     }
                     break;
                  case 3:
                     if(_loc4_ <= this.__disabledRanges[_loc5_].rangeEnd)
                     {
                        _loc3_.enabled = false;
                        this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                     }
                     break;
                  case 4:
                     _loc9_ = _loc4_.getFullYear() + "." + _loc4_.getMonth() + "." + _loc4_.getDate();
                     _loc11_ = this.__disabledRanges[_loc5_].getFullYear() + "." + this.__disabledRanges[_loc5_].getMonth() + "." + this.__disabledRanges[_loc5_].getDate();
                     if(_loc9_ == _loc11_)
                     {
                        _loc3_.enabled = false;
                        this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                     }
               }
               _loc5_ = _loc5_ + 1;
            }
         }
         _loc8_ = _loc8_ + 1;
      }
      _loc8_ = 1;
      _loc7_ = _loc12_ + _loc20_;
      while(_loc7_ < 42)
      {
         _loc2_ = _loc7_ % 7;
         _loc6_ = 1 + Math.floor(_loc7_ / 7);
         this["dayBlock" + _loc2_ + "label" + _loc6_].text = "";
         this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
         _loc7_ = _loc7_ + 1;
      }
      if(this.__disabledDays.length > 0)
      {
         _loc7_ = 0;
         while(_loc7_ < this.__disabledDays.length)
         {
            if(this.__disabledDays[_loc7_] >= 0 && this.__disabledDays[_loc7_] <= 6 && !isNaN(this.__disabledDays[_loc7_]))
            {
               _loc2_ = (7 + this.__disabledDays[_loc7_] - this.__firstDayOfWeek) % 7;
               _loc6_ = 1;
               while(_loc6_ < 7)
               {
                  this["dayBlock" + _loc2_ + "label0"].disabledArray[_loc6_] = true;
                  this.selectedCell = undefined;
                  this["dayBlock" + _loc2_ + "label" + _loc6_].enabled = false;
                  _loc6_ = _loc6_ + 1;
               }
            }
            _loc7_ = _loc7_ + 1;
         }
      }
      this.checkSelectedIndicator(_loc19_,_loc16_);
      this.__displayedMonth = newMonth;
      this.__displayedYear = newYear;
      _loc25_ = new Date(newYear,newMonth,1);
      _loc26_.dateDisplay.text = _loc26_.__monthNames[_loc25_.getMonth()] + " " + _loc25_.getFullYear();
      this.todayIndicator._alpha = this.todaysLabelReference == undefined ? 100 : (this.todaysLabelReference.enabled != false ? 100 : 30);
      this.invalidate();
   }
   function checkSelectedIndicator(columnIndex, selectCheck)
   {
      if(!this.selectedLabel.enabled)
      {
         if(selectCheck)
         {
            this.__selectedDate = undefined;
            this.selectedCell = undefined;
         }
         this.selectedIndicator._visible = false;
         return undefined;
      }
      if(this.__selectedDate != undefined && selectCheck)
      {
         this.selectedIndicator._visible = true;
      }
   }
   function getOffsetOfMonth(year, month)
   {
      var _loc3_ = new Date(year,month,1);
      var _loc2_ = _loc3_.getDay() - this.__firstDayOfWeek;
      return _loc2_ >= 0 ? _loc2_ : _loc2_ + 7;
   }
   function getNumberOfDaysInMonth(year, month)
   {
      var _loc1_;
      if(month == 1)
      {
         if(year % 4 == 0 && year % 100 != 0 || year % 400 == 0)
         {
            _loc1_ = 29;
         }
         else
         {
            _loc1_ = 28;
         }
      }
      else if(month == 3 || month == 5 || month == 8 || month == 10)
      {
         _loc1_ = 30;
      }
      else
      {
         _loc1_ = 31;
      }
      return _loc1_;
   }
   function stepDate(deltaY, deltaM)
   {
      var _loc4_ = this._parent;
      var _loc5_ = this.__displayedYear;
      var _loc6_ = this.__displayedMonth;
      var _loc3_ = _loc5_ + deltaY;
      var _loc2_ = _loc6_ + deltaM;
      while(_loc2_ < 0)
      {
         _loc3_ = _loc3_ - 1;
         _loc2_ += 12;
      }
      while(_loc2_ > 11)
      {
         _loc3_ = _loc3_ + 1;
         _loc2_ -= 12;
      }
      this.setSelectedMonthAndYear(_loc2_,_loc3_);
      if(_loc3_ > _loc5_)
      {
         _loc4_.dispatchScrollEvent("nextYear");
      }
      else if(_loc3_ < _loc5_)
      {
         _loc4_.dispatchScrollEvent("previousYear");
      }
      else if(_loc2_ > _loc6_)
      {
         _loc4_.dispatchScrollEvent("nextMonth");
      }
      else if(_loc2_ < _loc6_)
      {
         _loc4_.dispatchScrollEvent("previousMonth");
      }
   }
   function get showToday()
   {
      return this.__showToday;
   }
   function set showToday(b)
   {
      this.setShowToday(b);
   }
   function setShowToday(n)
   {
      if(this.__showToday != n)
      {
         this.__showToday = n;
      }
      this.setSelectedMonthAndYear(this.__displayedMonth,this.__displayedYear);
   }
   function get enabled()
   {
      return this.__enabled;
   }
   function set enabled(e)
   {
      this.setEnabled(e);
   }
   function setEnabled(f)
   {
      this.__enabled = f;
      var _loc3_ = 0;
      var _loc2_;
      while(_loc3_ < 7)
      {
         _loc2_ = 0;
         while(_loc2_ < 7)
         {
            this["dayBlock" + _loc3_ + "label" + _loc2_].enabled = f;
            this["dayBlock" + _loc3_ + "label0"].disabledArray[_loc2_] = f;
            _loc2_ = _loc2_ + 1;
         }
         _loc3_ = _loc3_ + 1;
      }
      if(!this.__enabled)
      {
         this.selectedIndicator._visible = false;
         this.todayIndicator._alpha = 30;
      }
      else
      {
         this.todayIndicator._alpha = 100;
         this.setSelectedMonthAndYear(this.__displayedMonth,this.__displayedYear);
      }
   }
   function get firstDayOfWeek()
   {
      return this.__firstDayOfWeek;
   }
   function set firstDayOfWeek(n)
   {
      this.setFirstDayOfWeek(n);
   }
   function setFirstDayOfWeek(b)
   {
      if(b < 0 || b > 6)
      {
         return undefined;
      }
      if(b == this.__firstDayOfWeek)
      {
         return undefined;
      }
      this.__firstDayOfWeek = b;
      this.drawDayNames();
      this.setSelectedMonthAndYear(this.__displayedMonth,this.__displayedYear);
   }
   function get displayedMonth()
   {
      return this.__displayedMonth;
   }
   function set displayedMonth(m)
   {
      this.setDisplayedMonth(m);
   }
   function setDisplayedMonth(mo)
   {
      if(mo < 0 || mo > 11)
      {
         return undefined;
      }
      if(mo == this.__displayedMonth)
      {
         return undefined;
      }
      if(!this.checkMonthValidity(mo))
      {
         this.__displayedMonth = mo;
         this.setSelectedMonthAndYear(mo,this.__displayedYear);
      }
   }
   function get displayedYear()
   {
      return this.__displayedYear;
   }
   function set displayedYear(y)
   {
      this.setDisplayedYear(y);
   }
   function setDisplayedYear(ye)
   {
      if(ye <= 0)
      {
         return undefined;
      }
      if(ye == this.__displayedYear)
      {
         return undefined;
      }
      if(!this.checkYearValidity(ye))
      {
         this.__displayedYear = ye;
         this.setSelectedMonthAndYear(this.__displayedMonth,ye);
      }
   }
   function get dayNames()
   {
      return this.getDayNames();
   }
   function getDayNames()
   {
      return this.__dayNames.slice(0);
   }
   function set dayNames(d)
   {
      this.setDayNames(d);
   }
   function setDayNames(dn)
   {
      var _loc2_;
      if(dn.length < 7)
      {
         _loc2_ = 0;
         while(_loc2_ < dn.length)
         {
            this.__dayNames[_loc2_] = dn[_loc2_];
            _loc2_ = _loc2_ + 1;
         }
      }
      else
      {
         this.__dayNames = dn.slice(0);
      }
      this.drawDayNames();
   }
   function get disabledDays()
   {
      return this.getDisabledDays();
   }
   function getDisabledDays()
   {
      var _loc4_ = new Array();
      var _loc2_ = 0;
      var _loc3_ = 0;
      while(_loc2_ < this.__disabledDays.length)
      {
         if(this.__disabledDays[_loc2_] > 0 && this.__disabledDays[_loc2_] < 6)
         {
            _loc4_[_loc3_] = this.__disabledDays[_loc2_];
            _loc3_ = _loc3_ + 1;
         }
         _loc2_ = _loc2_ + 1;
      }
      return _loc4_;
   }
   function set disabledDays(dd)
   {
      this.setDisabledDays(dd);
   }
   function setDisabledDays(d)
   {
      this.__disabledDays = d.slice(0);
      this.setSelectedMonthAndYear(this.__displayedMonth,this.__displayedYear);
   }
   function get autoScale()
   {
      return this.__autoScale;
   }
   function set autoScale(a)
   {
      this.setAutoScale(a);
   }
   function setAutoScale(au)
   {
      if(au != this.__autoScale)
      {
         this.__autoScale = au;
      }
   }
   function get cellHeight()
   {
      return this.__cellHeight;
   }
   function set cellHeight(c)
   {
      this.setCellHeight(c);
   }
   function setCellHeight(ce)
   {
      this.__cellHeight = ce;
   }
   function get cellWidth()
   {
      return this.__cellWidth;
   }
   function set cellWidth(c)
   {
      this.setCellWidth(c);
   }
   function setCellWidth(cw)
   {
      this.__cellWidth = cw;
   }
   function get colMargin()
   {
      return this.__colMargin;
   }
   function set colMargin(m)
   {
      this.setColMargin(m);
   }
   function setColMargin(cm)
   {
      this.__colMargin = cm;
   }
   function get leftMargin()
   {
      return this.__leftMargin;
   }
   function set leftMargin(l)
   {
      this.setLeftMargin(l);
   }
   function setLeftMargin(lm)
   {
      this.__leftMargin = lm;
   }
   function get rightMargin()
   {
      return this.__rightMargin;
   }
   function set rightMargin(r)
   {
      this.setRightMargin(r);
   }
   function setRightMargin(rm)
   {
      this.__rightMargin = rm;
   }
   function get dayToDateMargin()
   {
      return this.__dayToDateMargin;
   }
   function set dayToDateMargin(dtd)
   {
      this.setDayToDateMargin(dtd);
   }
   function setDayToDateMargin(dm)
   {
      this.__dayToDateMargin = dm;
   }
   function get dateMargin()
   {
      return this.__dateMargin;
   }
   function set dateMargin(dm)
   {
      this.setDateMargin(dm);
   }
   function setDateMargin(dtm)
   {
      this.__dateMargin = dtm;
   }
   function get selectableRange()
   {
      return this.__selectableRange;
   }
   function set selectableRange(sr)
   {
      this.setSelectableRange(sr);
   }
   function setSelectableRange(srn)
   {
      if(srn == undefined)
      {
         this.__selectableRange = undefined;
         this.setSelectedMonthAndYear(this.__displayedMonth,this.__displayedYear);
      }
      var _loc7_ = new Date();
      var _loc5_ = _loc7_.getMonth();
      var _loc6_ = _loc7_.getFullYear();
      var _loc3_;
      var _loc4_;
      var _loc8_;
      if(srn instanceof Date)
      {
         this.selRangeMode = 4;
         this.__selectableRange = new Date(srn.getFullYear(),srn.getMonth(),srn.getDate());
         _loc3_ = srn.getMonth();
         _loc4_ = srn.getFullYear();
      }
      else if(srn instanceof Object)
      {
         this.__selectableRange = new Object();
         if(srn.rangeStart == undefined && srn.rangeEnd != undefined)
         {
            this.selRangeMode = 3;
            this.__selectableRange.rangeEnd = srn.rangeEnd;
            if(_loc6_ <= this.__selectableRange.rangeEnd.getFullYear())
            {
               if(_loc5_ >= this.__selectableRange.rangeEnd.getMonth())
               {
                  _loc3_ = this.__selectableRange.rangeEnd.getMonth();
                  _loc4_ = this.__selectableRange.rangeEnd.getFullYear();
               }
               else if(_loc5_ <= this.__selectableRange.rangeEnd.getMonth())
               {
                  _loc3_ = _loc5_;
                  _loc4_ = _loc6_;
               }
            }
            else if(_loc6_ > this.__selectableRange.rangeEnd.getFullYear())
            {
               _loc3_ = this.__selectableRange.rangeEnd.getMonth();
               _loc4_ = this.__selectableRange.rangeEnd.getFullYear();
            }
            _loc8_ = this.__selectedDate == undefined ? false : (this.__selectedDate > this.__selectableRange.rangeEnd ? false : true);
         }
         else if(srn.rangeEnd == undefined && srn.rangeStart != undefined)
         {
            this.selRangeMode = 2;
            this.__selectableRange.rangeStart = srn.rangeStart;
            if(_loc6_ >= this.__selectableRange.rangeStart.getFullYear())
            {
               if(_loc5_ <= this.__selectableRange.rangeStart.getMonth())
               {
                  _loc3_ = this.__selectableRange.rangeStart.getMonth();
                  _loc4_ = this.__selectableRange.rangeStart.getFullYear();
               }
               else if(_loc5_ >= this.__selectableRange.rangeStart.getMonth())
               {
                  _loc3_ = _loc5_;
                  _loc4_ = _loc6_;
               }
            }
            else if(_loc6_ < this.__selectableRange.rangeStart.getFullYear())
            {
               _loc3_ = this.__selectableRange.rangeStart.getMonth();
               _loc4_ = this.__selectableRange.rangeStart.getFullYear();
            }
            _loc8_ = this.__selectedDate == undefined ? false : (this.__selectedDate < this.__selectableRange.rangeStart ? false : true);
         }
         else if(srn.rangeStart != undefined && srn.rangeEnd != undefined)
         {
            this.selRangeMode = 1;
            this.__selectableRange.rangeStart = srn.rangeStart;
            this.__selectableRange.rangeEnd = srn.rangeEnd;
            if(_loc7_ >= this.__selectableRange.rangeStart && _loc7_ <= this.__selectableRange.rangeEnd)
            {
               _loc3_ = _loc5_;
               _loc4_ = _loc6_;
            }
            else if(_loc7_ < this.__selectableRange.rangeStart)
            {
               _loc3_ = this.__selectableRange.rangeStart.getMonth();
               _loc4_ = this.__selectableRange.rangeStart.getFullYear();
            }
            else if(_loc7_ > this.__selectableRange.rangeEnd)
            {
               _loc3_ = this.__selectableRange.rangeEnd.getMonth();
               _loc4_ = this.__selectableRange.rangeEnd.getFullYear();
            }
            if(this.__selectedDate != undefined)
            {
               _loc8_ = !this.checkDateValidity(this.__selectedDate);
            }
         }
      }
      if(_loc8_)
      {
         this.setSelectedMonthAndYear(this.__selectedDate.getMonth(),this.__selectedDate.getFullYear());
      }
      else
      {
         this.__selectedDate = undefined;
         this.setSelectedMonthAndYear(_loc3_,_loc4_);
      }
   }
   function get disabledRanges()
   {
      return this.__disabledRanges.slice(0);
   }
   function set disabledRanges(dr)
   {
      this.setDisabledRanges(dr);
   }
   function setDisabledRanges(drn)
   {
      this.__disabledRanges = drn.slice(0);
      var _loc2_ = 0;
      while(_loc2_ < this.__disabledRanges.length)
      {
         if(this.__disabledRanges[_loc2_] instanceof Date)
         {
            this.disRangeMode[_loc2_] = 4;
            this.__disabledRanges[_loc2_] = new Date(drn[_loc2_].getFullYear(),drn[_loc2_].getMonth(),drn[_loc2_].getDate());
         }
         else if(this.__disabledRanges[_loc2_] instanceof Object)
         {
            this.__disabledRanges[_loc2_] = new Object();
            this.__disabledRanges[_loc2_] = drn[_loc2_];
            if(this.__disabledRanges[_loc2_].rangeStart == undefined && this.__disabledRanges[_loc2_].rangeEnd != undefined)
            {
               this.disRangeMode[_loc2_] = 3;
            }
            else if(this.__disabledRanges[_loc2_].rangeStart != undefined && this.__disabledRanges[_loc2_].rangeEnd == undefined)
            {
               this.disRangeMode[_loc2_] = 2;
            }
            else if(this.__disabledRanges[_loc2_].rangeStart != undefined && this.__disabledRanges[_loc2_].rangeEnd != undefined)
            {
               this.disRangeMode[_loc2_] = 1;
            }
         }
         _loc2_ = _loc2_ + 1;
      }
      this.setSelectedMonthAndYear(this.__displayedMonth,this.__displayedYear);
   }
   function get selectedDate()
   {
      return this.__selectedDate;
   }
   function set selectedDate(d)
   {
      this.setSelectedDate(d);
   }
   function setSelectedDate(sd)
   {
      if(!this.checkDateValidity(sd))
      {
         this.__selectedDate = sd;
         this.setSelectedMonthAndYear(this.__selectedDate.getMonth(),this.__selectedDate.getFullYear());
      }
   }
   function get dragSelectMode()
   {
      return this.__dragSelectMode;
   }
   function set dragSelectMode(b)
   {
      this.setDragSelectMode(b);
   }
   function setDragSelectMode(ds)
   {
      this.__dragSelectMode = ds;
   }
   function checkDateValidity(dt)
   {
      var _loc4_ = false;
      var _loc9_;
      if(this.__selectableRange != undefined)
      {
         _loc9_ = this.selRangeMode;
         switch(_loc9_)
         {
            case 1:
               if(dt < this.__selectableRange.rangeStart || dt > this.__selectableRange.rangeEnd)
               {
                  _loc4_ = true;
               }
               break;
            case 2:
               if(dt < this.__selectableRange.rangeStart)
               {
                  _loc4_ = true;
               }
               break;
            case 3:
               if(dt > this.__selectableRange.rangeEnd)
               {
                  _loc4_ = true;
               }
               break;
            case 4:
               if(dt > this.__selectableRange || dt < this.__selectableRange)
               {
                  _loc4_ = true;
               }
         }
      }
      var _loc2_;
      var _loc6_;
      var _loc7_;
      var _loc8_;
      if(this.__disabledRanges.length > 0)
      {
         _loc2_ = 0;
         while(_loc2_ < this.__disabledRanges.length)
         {
            _loc6_ = this.disRangeMode[_loc2_];
            switch(_loc6_)
            {
               case 1:
                  if(dt >= this.__disabledRanges[_loc2_].rangeStart && dt <= this.__disabledRanges[_loc2_].rangeEnd)
                  {
                     _loc4_ = true;
                  }
                  break;
               case 2:
                  if(dt >= this.__disabledRanges[_loc2_].rangeStart)
                  {
                     _loc4_ = true;
                  }
                  break;
               case 3:
                  if(dt <= this.__disabledRanges[_loc2_].rangeEnd)
                  {
                     _loc4_ = true;
                  }
                  break;
               case 4:
                  _loc7_ = dt.getFullYear() + "." + dt.getMonth() + "." + dt.getDate();
                  _loc8_ = this.__disabledRanges[_loc2_].getFullYear() + "." + this.__disabledRanges[_loc2_].getMonth() + "." + this.__disabledRanges[_loc2_].getDate();
                  if(_loc7_ == _loc8_)
                  {
                     _loc4_ = true;
                  }
            }
            _loc2_ = _loc2_ + 1;
         }
      }
      var _loc5_;
      if(this.__disabledDays.length > 0)
      {
         _loc5_ = 0;
         while(_loc5_ < this.__disabledDays.length)
         {
            if(dt.getDay() == this.__disabledDays[_loc5_])
            {
               _loc4_ = true;
            }
            _loc5_ = _loc5_ + 1;
         }
      }
      return _loc4_;
   }
   function checkMonthValidity(m)
   {
      var _loc2_ = false;
      var _loc4_;
      if(this.__selectableRange != undefined)
      {
         _loc4_ = this.selRangeMode;
         switch(_loc4_)
         {
            case 1:
               if(m < this.__selectableRange.rangeStart.getMonth() || m > this.__selectableRange.rangeEnd.getMonth())
               {
                  _loc2_ = true;
               }
               break;
            case 2:
               if(m < this.__selectableRange.rangeStart.getMonth())
               {
                  _loc2_ = true;
               }
               break;
            case 3:
               if(m > this.__selectableRange.rangeEnd.getMonth())
               {
                  _loc2_ = true;
               }
               break;
            case 4:
               if(m > this.__selectableRange.getMonth() || m < this.__selectableRange.getMonth())
               {
                  _loc2_ = true;
               }
         }
      }
      return _loc2_;
   }
   function checkYearValidity(y)
   {
      var _loc2_ = false;
      var _loc4_;
      if(this.__selectableRange != undefined)
      {
         _loc4_ = this.selRangeMode;
         switch(_loc4_)
         {
            case 1:
               if(y < this.__selectableRange.rangeStart.getFullYear() || y > this.__selectableRange.rangeEnd.getFullYear())
               {
                  _loc2_ = true;
               }
               break;
            case 2:
               if(y < this.__selectableRange.rangeStart.getFullYear())
               {
                  _loc2_ = true;
               }
               break;
            case 3:
               if(y > this.__selectableRange.rangeEnd.getFullYear())
               {
                  _loc2_ = true;
               }
               break;
            case 4:
               if(y > this.__selectableRange.getFullYear() || y < this.__selectableRange.getFullYear())
               {
                  _loc2_ = true;
               }
         }
      }
      return _loc2_;
   }
   function invalidateStyle()
   {
      this.selectedIndicator.invalidateStyle();
      this.rollOverIndicator.invalidateStyle();
      this.todayIndicator.invalidateStyle();
   }
}
