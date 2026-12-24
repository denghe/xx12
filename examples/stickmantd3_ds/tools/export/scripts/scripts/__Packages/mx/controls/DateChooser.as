class mx.controls.DateChooser extends mx.core.UIComponent
{
   var __height;
   var __width;
   var _parent;
   var backMonthButton;
   var backMonthHit;
   var background_mc;
   var border_mc;
   var boundingBox;
   var calHeader;
   var createClassObject;
   var createEmptyMovieClip;
   var createLabel;
   var dateDisplay;
   var dateGrid;
   var dispatchEvent;
   var fwdMonthButton;
   var fwdMonthHit;
   var sizeXRatio;
   var sizeYRatio;
   var styleName;
   static var symbolName = "DateChooser";
   static var symbolOwner = mx.controls.DateChooser;
   var className = "DateChooser";
   static var version = "2.0.2.127";
   var __enabled = true;
   var __monthNames = ["January","February","March","April","May","June","July","August","September","October","November","December"];
   var uninitializer = undefined;
   var _color = {headerColor:1,backgroundColor:1};
   var clipParameters = {showToday:1,firstDayOfWeek:1,monthNames:1,dayNames:1,disabledDays:1};
   static var mergedClipParameters = mx.core.UIObject.mergeClipParameters(mx.controls.DateChooser.prototype.clipParameters,mx.core.UIComponent.prototype.clipParameters);
   var distance = 1;
   var gridY = 41;
   var defaultWidth = 205;
   var defaultHeight = 214;
   var dateGridDepth = 5;
   var backgroundDepth = 1;
   var borderDepth = 2;
   var headerDepth = 3;
   var headerDisplayDepth = 4;
   var buttonHitAreaDepth = 8;
   var fwdMonthButtonSkinID = 6;
   var fwdMonthButtonUpSymbolName = "fwdMonthUp";
   var fwdMonthButtonDownSymbolName = "fwdMonthDown";
   var fwdMonthButtonDisabledSymbolName = "fwdMonthDisabled";
   var backMonthButtonSkinID = 7;
   var backMonthButtonUpSymbolName = "backMonthUp";
   var backMonthButtonDownSymbolName = "backMonthDown";
   var backMonthButtonDisabledSymbolName = "backMonthDisabled";
   var previousSelectedCellIndex = undefined;
   function DateChooser()
   {
      super();
   }
   function init()
   {
      super.init();
      this.tabEnabled = false;
      this.boundingBox._visible = false;
      this.boundingBox._width = this.boundingBox._height = 0;
   }
   function createChildren()
   {
      var _loc5_ = this.width;
      var _loc11_ = this.height;
      this.createEmptyMovieClip("background_mc",this.backgroundDepth);
      var _loc3_ = this.background_mc;
      _loc3_.onPress = function()
      {
      };
      _loc3_.useHandCursor = false;
      this.createEmptyMovieClip("border_mc",this.borderDepth);
      var _loc10_ = this.border_mc;
      this.sizeXRatio = _loc5_ / this.defaultWidth;
      this.sizeYRatio = _loc11_ / this.defaultHeight;
      _loc3_.beginFill(16777215,100);
      _loc3_.lineTo(_loc5_,0);
      _loc3_.lineTo(_loc5_,_loc11_);
      _loc3_.lineTo(0,_loc11_);
      _loc3_.lineTo(0,0);
      _loc3_.endFill();
      _loc3_.styleName = this;
      mx.skins.ColoredSkinElement.setColorStyle(_loc3_,"backgroundColor");
      _loc10_.lineStyle(0,0,100);
      _loc10_.lineTo(_loc5_,0);
      _loc10_.lineTo(_loc5_,_loc11_);
      _loc10_.lineTo(0,_loc11_);
      _loc10_.lineTo(0,0);
      mx.skins.ColoredSkinElement.setColorStyle(_loc10_,"borderColor");
      if(_global.styles.CalendarLayout != undefined)
      {
         this.styleName = _global.styles.CalendarLayout;
      }
      this.createClassObject(mx.controls.CalendarLayout,"dateGrid",this.dateGridDepth,{styleName:this});
      for(var _loc12_ in this.uninitializer)
      {
         this.dateGrid[_loc12_] = this.uninitializer[_loc12_];
      }
      this.dateGrid.move(0,41 * this.sizeYRatio);
      this.createEmptyMovieClip("calHeader",this.headerDepth);
      var _loc4_ = this.calHeader;
      _loc4_.beginFill(3708547,100);
      _loc4_.moveTo(1,1);
      _loc4_.lineTo(_loc5_ - 1,1);
      _loc4_.lineTo(_loc5_ - 1,30 * this.sizeYRatio);
      _loc4_.lineTo(1,30 * this.sizeYRatio);
      _loc4_.lineTo(1,1);
      _loc4_.endFill();
      _loc4_.styleName = this;
      mx.skins.ColoredSkinElement.setColorStyle(_loc4_,"headerColor");
      this.createLabel("dateDisplay",this.headerDisplayDepth);
      this.dateDisplay._width = 120 * this.sizeXRatio;
      this.dateDisplay._height = 20 * this.sizeYRatio;
      this.dateDisplay._x = 45 * this.sizeXRatio;
      this.dateDisplay._y = 5 * this.sizeYRatio;
      this.dateDisplay.readOnly = true;
      this.dateDisplay.selectable = false;
      this.dateDisplay.setStyle("styleName","HeaderDateText");
      this.dateDisplay.text = this.monthNames[this.displayedMonth] + " " + this.displayedYear;
      this.createClassObject(mx.controls.SimpleButton,"fwdMonthButton",this.fwdMonthButtonSkinID);
      var _loc9_ = this.fwdMonthButton;
      _loc9_.autoRepeat = false;
      _loc9_.tabEnabled = false;
      _loc9_.move(_loc5_ - 12 * this.sizeXRatio - 6 * this.sizeXRatio,8 * this.sizeYRatio);
      _loc9_.falseUpSkin = this.fwdMonthButtonUpSymbolName;
      _loc9_.falseDownSkin = this.fwdMonthButtonDownSymbolName;
      _loc9_.falseDisabledSkin = this.fwdMonthButtonDisabledSymbolName;
      _loc9_.buttonDownHandler = this.fwdMonthButtonDownHandler;
      this.createClassObject(mx.controls.SimpleButton,"backMonthButton",this.backMonthButtonSkinID);
      var _loc8_ = this.backMonthButton;
      _loc8_.tabEnabled = false;
      _loc8_.autoRepeat = false;
      _loc8_.move(12 * this.sizeXRatio,8 * this.sizeYRatio);
      _loc8_.falseUpSkin = this.backMonthButtonUpSymbolName;
      _loc8_.falseDownSkin = this.backMonthButtonDownSymbolName;
      _loc8_.falseDisabledSkin = this.backMonthButtonDisabledSymbolName;
      _loc8_.buttonDownHandler = this.backMonthButtonDownHandler;
      var _loc7_ = this.fwdMonthButton._x;
      var _loc6_ = this.fwdMonthButton._y;
      this.createEmptyMovieClip("fwdMonthHit",this.buttonHitAreaDepth);
      this.fwdMonthHit.beginFill(13369344,50);
      this.fwdMonthHit.moveTo(_loc7_ - 6.2 * this.sizeXRatio,_loc6_ - 2.3 * this.sizeYRatio);
      this.fwdMonthHit.lineTo(_loc7_ + 12 * this.sizeXRatio,_loc6_ - 2.3 * this.sizeYRatio);
      this.fwdMonthHit.lineTo(_loc7_ + 12 * this.sizeXRatio,_loc6_ + 16 * this.sizeYRatio);
      this.fwdMonthHit.lineTo(_loc7_ - 6.2 * this.sizeXRatio,_loc6_ + 16 * this.sizeYRatio);
      this.fwdMonthHit.lineTo(_loc7_ - 6.2 * this.sizeXRatio,_loc6_ - 2.3 * this.sizeYRatio);
      this.fwdMonthHit.endFill();
      this.fwdMonthHit._visible = false;
      this.fwdMonthButton.hitArea = this.fwdMonthHit;
      _loc7_ = this.backMonthButton._x;
      _loc6_ = this.backMonthButton._y;
      this.createEmptyMovieClip("backMonthHit",this.buttonHitAreaDepth + 1);
      this.backMonthHit.beginFill(13369344,50);
      this.backMonthHit.lineTo(this.fwdMonthHit._width,0);
      this.backMonthHit.lineTo(this.fwdMonthHit._width,this.fwdMonthHit._height);
      this.backMonthHit.lineTo(0,this.fwdMonthHit._height);
      this.backMonthHit.lineTo(0,0);
      this.backMonthHit.endFill();
      this.backMonthHit._x = _loc7_ - 6 * this.sizeXRatio;
      this.backMonthHit._y = _loc6_ - 2.3 * this.sizeYRatio;
      this.backMonthHit._visible = false;
      this.backMonthButton.hitArea = this.backMonthHit;
   }
   function invalidateStyle()
   {
      this.dateGrid.invalidateStyle();
      this.calHeader.invalidateStyle();
      this.background_mc.invalidateStyle();
      this.border_mc.invalidateStyle();
   }
   function setStyle(n, val)
   {
      var _loc4_ = val != " " ? val : undefined;
      this.dateDisplay[n] = _loc4_;
      this.dateGrid.setStyle(n,val);
      super.setStyle(n,val);
   }
   function setSize(w, h, noEvent)
   {
      if(w <= 1 || h <= 1)
      {
         return undefined;
      }
      var _loc10_ = this.width;
      var _loc9_ = this.height;
      this.sizeXRatio = w / _loc10_;
      this.sizeYRatio = h / _loc9_;
      this.background_mc._width = w;
      this.background_mc._height = h;
      this.border_mc._width = w;
      this.border_mc._height = h;
      this.calHeader._xscale = this.background_mc._xscale;
      this.calHeader._yscale = this.background_mc._yscale;
      var _loc5_ = buttonWidth._width * this.sizeXRatio;
      var _loc6_ = _loc5_._height * this.sizeYRatio;
      this.backMonthButton.setSize(_loc5_,_loc6_);
      this.fwdMonthButton.setSize(_loc5_,_loc6_);
      var _loc8_ = this.backMonthButton._x * this.sizeXRatio;
      var _loc7_ = this.backMonthButton._y * this.sizeYRatio;
      var _loc16_ = this.fwdMonthButton._x * this.sizeXRatio;
      var _loc15_ = this.fwdMonthButton._y * this.sizeYRatio;
      this.backMonthButton._x = _loc8_;
      this.backMonthButton._y = _loc7_;
      this.fwdMonthButton._x = _loc16_;
      this.fwdMonthButton._y = _loc15_;
      this.backMonthHit._x *= this.sizeXRatio;
      this.backMonthHit._y *= this.sizeYRatio;
      this.backMonthHit._width *= this.sizeXRatio;
      this.backMonthHit._height *= this.sizeYRatio;
      this.fwdMonthHit._x *= this.sizeXRatio;
      this.fwdMonthHit._y *= this.sizeYRatio;
      this.fwdMonthHit._width *= this.sizeXRatio;
      this.fwdMonthHit._height *= this.sizeYRatio;
      this.dateDisplay._width *= this.sizeXRatio;
      this.dateDisplay._height *= this.sizeYRatio;
      var _loc13_ = this.dateDisplay._x * this.sizeXRatio;
      var _loc11_ = this.dateDisplay._y * this.sizeYRatio;
      this.dateDisplay._x = _loc13_;
      this.dateDisplay._y = _loc11_;
      var _loc14_;
      var _loc12_;
      if(this.dateGrid.autoScale)
      {
         _loc14_ = this.dateGrid._x * this.sizeXRatio;
         this.dateGrid._x = _loc14_;
         _loc12_ = this.dateGrid._y * this.sizeYRatio;
         this.dateGrid._y = _loc12_;
      }
      this.dateGrid.setSize(w,h,noEvent);
      super.setSize(w,h,noEvent);
      this.__width = w;
      this.__height = h;
   }
   function getInitializer()
   {
      if(this.uninitializer == undefined)
      {
         this.uninitializer = new Object();
      }
      return true;
   }
   function get showToday()
   {
      if(this.__enabled)
      {
         return this.dateGrid.showToday;
      }
   }
   function set showToday(n)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(this.dateGrid == undefined && this.getInitializer())
      {
         this.uninitializer.showToday = n;
      }
      else
      {
         this.dateGrid.showToday = n;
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
      this.fwdMonthButton.enabled = b;
      this.backMonthButton.enabled = b;
      this.dateDisplay.enabled = b;
      this.dateGrid.enabled = b;
   }
   function get firstDayOfWeek()
   {
      if(this.__enabled)
      {
         return this.dateGrid.firstDayOfWeek;
      }
   }
   function set firstDayOfWeek(n)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(this.dateGrid == undefined && this.getInitializer())
      {
         this.uninitializer.firstDayOfWeek = n;
      }
      else
      {
         this.dateGrid.firstDayOfWeek = n;
      }
   }
   function get displayedMonth()
   {
      if(this.__enabled)
      {
         return this.dateGrid.displayedMonth;
      }
   }
   function set displayedMonth(m)
   {
      if(!this.__enabled)
      {
         return;
      }
      this.dateGrid.displayedMonth = m;
      this.dateDisplay.text = this.monthNames[this.dateGrid.displayedMonth] + " " + this.displayedYear;
   }
   function get displayedYear()
   {
      if(this.__enabled)
      {
         return this.dateGrid.displayedYear;
      }
   }
   function set displayedYear(y)
   {
      if(!this.__enabled)
      {
         return;
      }
      this.dateGrid.displayedYear = y;
      this.dateDisplay.text = this.monthNames[this.displayedMonth] + " " + this.displayedYear;
   }
   function get dayNames()
   {
      if(this.__enabled)
      {
         if(this.dateGrid == undefined && this.getInitializer())
         {
            return this.uninitializer.dayNames;
         }
         return this.dateGrid.dayNames;
      }
   }
   function set dayNames(d)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(this.dateGrid == undefined && this.getInitializer())
      {
         this.uninitializer.dayNames = d;
      }
      else
      {
         this.dateGrid.dayNames = d;
      }
   }
   function get disabledDays()
   {
      if(this.__enabled)
      {
         if(this.dateGrid == undefined && this.getInitializer())
         {
            return this.uninitializer.disabledDays;
         }
         return this.dateGrid.disabledDays;
      }
   }
   function set disabledDays(dd)
   {
      if(!this.__enabled)
      {
         return;
      }
      if(this.dateGrid == undefined && this.getInitializer())
      {
         this.uninitializer.disabledDays = dd;
      }
      else
      {
         this.dateGrid.disabledDays = dd;
      }
   }
   function get selectableRange()
   {
      if(this.__enabled)
      {
         return this.dateGrid.selectableRange;
      }
   }
   function set selectableRange(sRange)
   {
      if(!this.__enabled)
      {
         return;
      }
      this.dateGrid.selectableRange = sRange;
   }
   function get disabledRanges()
   {
      if(this.__enabled)
      {
         return this.dateGrid.disabledRanges;
      }
   }
   function set disabledRanges(r)
   {
      if(!this.__enabled)
      {
         return;
      }
      this.dateGrid.disabledRanges = r.slice(0);
   }
   function get selectedDate()
   {
      if(this.__enabled)
      {
         return this.dateGrid.selectedDate;
      }
   }
   function set selectedDate(s)
   {
      if(!this.__enabled)
      {
         return;
      }
      this.dateGrid.selectedDate = s;
      this.dateDisplay.text = this.monthNames[this.displayedMonth] + " " + this.displayedYear;
   }
   function get monthNames()
   {
      if(this.__enabled)
      {
         return this.getMonthNames();
      }
   }
   function getMonthNames()
   {
      return this.__monthNames;
   }
   function set monthNames(a)
   {
      if(!this.__enabled)
      {
         return;
      }
      this.setMonthNames(a);
   }
   function setMonthNames(a)
   {
      this.__monthNames = new Array();
      var _loc2_ = 0;
      while(_loc2_ < a.length)
      {
         this.__monthNames[_loc2_] = a[_loc2_];
         _loc2_ = _loc2_ + 1;
      }
      if(this.dateGrid != undefined)
      {
         this.dateDisplay.text = this.__monthNames[this.displayedMonth] + " " + this.displayedYear;
      }
   }
   function fwdMonthButtonDownHandler()
   {
      var _loc2_ = this._parent;
      var _loc3_ = new Date(_loc2_.displayedYear,_loc2_.displayedMonth,_loc2_.selectableRange.rangeEnd.getDate());
      if(_loc2_.selectableRange != undefined && (_loc2_.dateGrid.selRangeMode == 1 || _loc2_.dateGrid.selRangeMode == 3))
      {
         if(_loc2_.selectableRange.rangeEnd > _loc3_)
         {
            _loc2_.dateGrid.stepDate(0,1);
            _loc2_.dateDisplay.text = _loc2_.monthNames[_loc2_.displayedMonth] + " " + _loc2_.displayedYear;
         }
      }
      else if(_loc2_.dateGrid.selRangeMode != 4 || _loc2_.selectableRange == undefined)
      {
         _loc2_.dateGrid.stepDate(0,1);
         _loc2_.dateDisplay.text = _loc2_.monthNames[_loc2_.displayedMonth] + " " + _loc2_.displayedYear;
      }
   }
   function backMonthButtonDownHandler()
   {
      var _loc2_ = this._parent;
      var _loc3_ = new Date(_loc2_.displayedYear,_loc2_.displayedMonth,_loc2_.selectableRange.rangeStart.getDate());
      if(_loc2_.selectableRange != undefined && (_loc2_.dateGrid.selRangeMode == 1 || _loc2_.dateGrid.selRangeMode == 2))
      {
         if(_loc2_.selectableRange.rangeStart < _loc3_)
         {
            _loc2_.dateGrid.stepDate(0,-1);
            _loc2_.dateDisplay.text = _loc2_.monthNames[_loc2_.displayedMonth] + " " + _loc2_.displayedYear;
         }
      }
      else if(_loc2_.dateGrid.selRangeMode != 4 || _loc2_.selectableRange == undefined)
      {
         _loc2_.dateGrid.stepDate(0,-1);
         _loc2_.dateDisplay.text = _loc2_.monthNames[_loc2_.displayedMonth] + " " + _loc2_.displayedYear;
      }
   }
   function dispatchScrollEvent(detail)
   {
      this.dispatchEvent({type:"scroll",detail:detail});
   }
   function dispatchChangeEvent()
   {
      this.dispatchEvent({type:"change"});
   }
}
