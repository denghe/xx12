      private var krFrame:int = 0;
      private var krBD:flash.display.BitmapData = null;
      private var krPolling:Boolean = false;
      private var krCount:int = 0;
      private var krStop:Boolean = false;

      private function krTrim(param1:String) : String
      {
         var _s:String = param1;
         var _c:String = "";
         while(_s.length > 0)
         {
            _c = _s.charAt(0);
            if(_c != " " && _c != "\r" && _c != "\n" && _c != "\t")
            {
               break;
            }
            _s = _s.substr(1);
         }
         while(_s.length > 0)
         {
            _c = _s.charAt(_s.length - 1);
            if(_c != " " && _c != "\r" && _c != "\n" && _c != "\t")
            {
               break;
            }
            _s = _s.substr(0,_s.length - 1);
         }
         return _s;
      }

      private function krLog(param1:String) : void
      {
         var _req:flash.net.URLRequest = new flash.net.URLRequest("http://127.0.0.1:8712/log");
         _req.method = flash.net.URLRequestMethod.POST;
         _req.contentType = "text/plain";
         _req.data = param1;
         var _u:flash.net.URLLoader = new flash.net.URLLoader();
         _u.load(_req);
      }

      private function krTick(param1:flash.events.Event) : void
      {
         if(this.krStop)
         {
            return;
         }
         this.krFrame++;
         if(this.krFrame == 3)
         {
            this.krLog("kr up " + this.stage.stageWidth + "x" + this.stage.stageHeight);
         }
         if(this.krPolling)
         {
            return;
         }
         this.krPolling = true;
         var _l:flash.net.URLLoader = new flash.net.URLLoader();
         _l.dataFormat = flash.net.URLLoaderDataFormat.TEXT;
         _l.addEventListener(flash.events.Event.COMPLETE,this.krOnCmd);
         _l.addEventListener(flash.events.IOErrorEvent.IO_ERROR,this.krOnErr);
         var _req:flash.net.URLRequest = new flash.net.URLRequest("http://127.0.0.1:8712/cmd?f=" + this.krFrame);
         _l.load(_req);
      }

      private function krOnErr(param1:flash.events.Event) : void
      {
         this.krPolling = false;
      }

      private function krOnCmd(param1:flash.events.Event) : void
      {
         this.krPolling = false;
         try
         {
            var _l:flash.net.URLLoader = flash.net.URLLoader(param1.currentTarget);
            var _t:String = String(_l.data);
            if(_t == null || _t.length == 0)
            {
               return;
            }
            this.krRun(_t);
         }
         catch(err:Error)
         {
            this.krLog("cmd error " + err.errorID + " " + err.message);
         }
      }

      private function krRun(param1:String) : void
      {
         var _a:Array = param1.split("\n");
         var _i:int = 0;
         var _did:Boolean = false;
         while(_i < _a.length)
         {
            var _s:String = this.krTrim(String(_a[_i]));
            _i++;
            if(_s.length == 0)
            {
               continue;
            }
            var _p:Array = _s.split(" ");
            if(_p[0] == "click")
            {
               this.krClick(Number(_p[1]),Number(_p[2]));
               _did = true;
            }
            else if(_p[0] == "move")
            {
               this.krMove(Number(_p[1]),Number(_p[2]));
            }
            else if(_p[0] == "cap")
            {
               this.krShot(String(_p[1]));
            }
            else if(_p[0] == "pressg")
            {
               this.krPressG(String(_p[1]),Number(_p[2]),Number(_p[3]));
               _did = true;
            }
            else if(_p[0] == "pressc")
            {
               this.krPressC(String(_p[1]),false);
               _did = true;
            }
            else if(_p[0] == "hoverc")
            {
               this.krPressC(String(_p[1]),true);
               _did = true;
            }
            else if(_p[0] == "go")
            {
               try
               {
                  var _gm:Object = this.getChildAt(0);
                  var _mp:Object = _gm["map"];
                  if(_mp == null)
                  {
                     this.krLog("no map");
                  }
                  else
                  {
                     _mp["startLevel"](int(_p[1]),int(_p[2]));
                     this.krLog("go " + _p[1] + " ok");
                  }
               }
               catch(e1:Error)
               {
                  this.krLog("go error " + e1.errorID);
               }
            }
            else if(_p[0] == "hitclick")
            {
               this.krHitClick(Number(_p[1]),Number(_p[2]));
               _did = true;
            }
            else if(_p[0] == "thumbs")
            {
               this.krThumbs(this,"",0);
            }
            else if(_p[0] == "stclick")
            {
               this.krStageClick(Number(_p[1]),Number(_p[2]));
               _did = true;
            }
            else if(_p[0] == "stmove")
            {
               this.krStageMove(Number(_p[1]),Number(_p[2]));
            }
            else if(_p[0] == "map")
            {
               this.loadGame("save_1");
               var _k:int = 1;
               while(_k < this.numChildren)
               {
                  this.getChildAt(_k).visible = false;
                  _k++;
               }
               this.krLog("map ok kids=" + this.numChildren);
            }
            else if(_p[0] == "level")
            {
               this.krLevel(int(_p[1]),int(_p[2]));
            }
            else if(_p[0] == "pressi")
            {
               this.krPressPath(String(_p[1]));
               _did = true;
            }
            else if(_p[0] == "evp")
            {
               this.krEvPath(String(_p[1]),String(_p[2]));
               _did = true;
            }
            else if(_p[0] == "mkpowersign")
            {
               this.krMakePowerSign(Number(_p[1]),Number(_p[2]));
               _did = true;
            }
            else if(_p[0] == "sendnote")
            {
               this.krSendNote(String(_p[1]));
               _did = true;
            }
            else if(_p[0] == "evn")
            {
               this.krEvName(String(_p[1]),String(_p[2]));
               _did = true;
            }
            else if(_p[0] == "tree2")
            {
               this.krTree2(this,"",0,5);
            }
            else if(_p[0] == "tree")
            {
               this.krTree(this,"",0);
            }
            else if(_p[0] == "press")
            {
               this.krPress(String(_p[1]));
               _did = true;
            }
            else if(_p[0] == "probe")            {
               var _i2:int = 0;
               var _ch:String = "";
               while(_i2 < this.numChildren)
               {
                  var _c2:flash.display.DisplayObject = this.getChildAt(_i2);
                  _ch += _i2 + "=" + _c2.name + "/" + (("currentFrame" in _c2) ? _c2["currentFrame"] : "-") + " ";
                  _i2++;
               }
               this.krLog("probe f=" + this.currentFrame + " kids " + _ch);
            }
            else if(_p[0] == "quit")
            {
               this.krStop = true;
               return;
            }
            else
            {
               this.krLog("skip [" + _s + "]");
            }
         }
         if(_did)
         {
            this.krCount++;
            this.krShot("c" + this.krCount);
         }
      }

      private function krTarget(param1:Number, param2:Number) : flash.display.InteractiveObject
      {
         var _objs:Array = this.stage.getObjectsUnderPoint(new flash.geom.Point(param1,param2));
         var _t:flash.display.DisplayObject = null;
         var _i:int = 0;
         while(_i < _objs.length)
         {
            if(_objs[_i] is flash.display.InteractiveObject)
            {
               _t = flash.display.DisplayObject(_objs[_i]);
            }
            _i++;
         }
         if(_t == null)
         {
            _t = this;
         }
         return flash.display.InteractiveObject(_t);
      }

      private function krFind(param1:flash.display.DisplayObjectContainer, param2:String) : flash.display.DisplayObject
      {
         if(param1.name == param2)
         {
            return param1;
         }
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _c:flash.display.DisplayObject = param1.getChildAt(_i);
            _i++;
            if(_c is flash.display.DisplayObjectContainer)
            {
               var _r:flash.display.DisplayObject = this.krFind(flash.display.DisplayObjectContainer(_c),param2);
               if(_r != null)
               {
                  return _r;
               }
            }
         }
         return null;
      }

      private function krTree(param1:flash.display.DisplayObjectContainer, param2:String, param3:int) : void
      {
         if(param3 > 6)
         {
            return;
         }
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _d:flash.display.DisplayObject = param1.getChildAt(_i);
            var _nm:String = param2 + "/" + _i + ":" + _d.name;
            if(_d.name.indexOf("instance") != 0)
            {
               this.krLog("T " + _nm);
            }
            if(_d is flash.display.DisplayObjectContainer)
            {
               this.krTree(flash.display.DisplayObjectContainer(_d),_nm,param3 + 1);
            }
            _i++;
         }
      }

      private function krTree2(param1:flash.display.DisplayObjectContainer, param2:String, param3:int, param4:int) : void
      {
         if(param3 > param4)
         {
            return;
         }
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _d:flash.display.DisplayObject = param1.getChildAt(_i);
            var _p3:String = param2 + "/" + _i;
            var _g2:flash.geom.Point = _d.localToGlobal(new flash.geom.Point(0,0));
            this.krLog("U " + _p3 + " " + _d.name + " [" + getQualifiedClassName(_d) + "] g=" + int(_g2.x) + "," + int(_g2.y));
            if(_d is flash.display.DisplayObjectContainer)
            {
               this.krTree2(flash.display.DisplayObjectContainer(_d),_p3,param3 + 1,param4);
            }
            _i++;
         }
      }

      private function krThumbs(param1:flash.display.DisplayObjectContainer, param2:String, param3:int) : void
      {
         if(param3 > 10)
         {
            return;
         }
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _d:flash.display.DisplayObject = param1.getChildAt(_i);
            var _p2:String = param2.length == 0 ? String(_i) : param2 + "." + _i;
            var _io:flash.display.InteractiveObject = _d as flash.display.InteractiveObject;
            if(_io != null && _io.buttonMode)
            {
               var _g:flash.geom.Point = _d.localToGlobal(new flash.geom.Point(0,0));
               this.krLog("TB " + _p2 + " " + _d.name + " g=" + int(_g.x) + "," + int(_g.y) + " wh=" + int(_d.width) + "x" + int(_d.height) + " vis=" + _d.visible);
            }
            if(_d is flash.display.DisplayObjectContainer)
            {
               this.krThumbs(flash.display.DisplayObjectContainer(_d),_p2,param3 + 1);
            }
            _i++;
         }
      }

      private var krBest:flash.display.DisplayObject = null;
      private var krBestArea:Number = 1e9;

      private function krScan(param1:flash.display.DisplayObjectContainer, param2:Number, param3:Number) : void
      {
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _d:flash.display.DisplayObject = param1.getChildAt(_i);
            _i++;
            if(!_d.visible || _d.alpha <= 0)
            {
               continue;
            }
            if(!_d.hitTestPoint(param2,param3,true))
            {
               continue;
            }
            var _io2:flash.display.InteractiveObject = _d as flash.display.InteractiveObject;
            if(_io2 != null && _io2.buttonMode)
            {
               var _r:flash.geom.Rectangle = _d.getBounds(this);
               var _area:Number = _r.width * _r.height;
               if(_area < this.krBestArea)
               {
                  this.krBestArea = _area;
                  this.krBest = _d;
               }
            }
            if(_d is flash.display.DisplayObjectContainer)
            {
               this.krScan(flash.display.DisplayObjectContainer(_d),param2,param3);
            }
         }
      }

      private function krHitClick(param1:Number, param2:Number) : void
      {
         this.krBest = null;
         this.krBestArea = 1e9;
         this.krScan(this,param1,param2);
         if(this.krBest == null)
         {
            this.krLog("nohit " + param1 + "," + param2);
            return;
         }
         var _io:flash.display.InteractiveObject = flash.display.InteractiveObject(this.krBest);
         this.krStageMove(param1,param2);
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.ROLL_OVER,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_DOWN,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_UP,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.CLICK,true,true,1,1,_io));
         this.krLog("hitclick " + param1 + "," + param2 + " -> " + this.krBest.name + " area=" + int(this.krBestArea));
      }

      private var krCand:flash.display.DisplayObject = null;
      private var krCandD:Number = 99;

      private function krScanG(param1:flash.display.DisplayObjectContainer, param2:String, param3:Number, param4:Number) : void
      {
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _d:flash.display.DisplayObject = param1.getChildAt(_i);
            _i++;
            var _cn:String = getQualifiedClassName(_d);
            if(_cn.indexOf(param2) >= 0)
            {
               var _p:flash.geom.Point = _d.localToGlobal(new flash.geom.Point(0,0));
               var _dist:Number = Math.abs(_p.x - param3) + Math.abs(_p.y - param4);
               if(_p.x > -4000 && _dist < 40 && _dist < this.krCandD)
               {
                  this.krCandD = _dist;
                  this.krCand = _d;
               }
            }
            if(_d is flash.display.DisplayObjectContainer)
            {
               this.krScanG(flash.display.DisplayObjectContainer(_d),param2,param3,param4);
            }
         }
      }

      private function krPressG(param1:String, param2:Number, param3:Number) : void
      {
         this.krCand = null;
         this.krCandD = 99;
         this.krScanG(this,param1,param2,param3);
         if(this.krCand == null)
         {
            this.krLog("nog " + param1 + " " + param2 + "," + param3);
            return;
         }
         var _io:flash.display.InteractiveObject = this.krCand as flash.display.InteractiveObject;
         if(_io == null)
         {
            this.krLog("nog-io " + param1);
            return;
         }
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_DOWN,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_UP,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.CLICK,true,true,1,1,_io));
         this.krLog("pressg " + param1 + " " + int(param2) + "," + int(param3) + " -> " + getQualifiedClassName(this.krCand) + " d=" + int(this.krCandD));
      }

      private var krCandAny:flash.display.DisplayObject = null;

      private function krScanC(param1:flash.display.DisplayObjectContainer, param2:String) : void
      {
         if(this.krCandAny != null)
         {
            return;
         }
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _d:flash.display.DisplayObject = param1.getChildAt(_i);
            _i++;
            if(getQualifiedClassName(_d).indexOf(param2) >= 0)
            {
               this.krCandAny = _d;
               return;
            }
            if(_d is flash.display.DisplayObjectContainer)
            {
               this.krScanC(flash.display.DisplayObjectContainer(_d),param2);
               if(this.krCandAny != null)
               {
                  return;
               }
            }
         }
      }

      private function krPressC(param1:String, param2:Boolean) : void
      {
         this.krCandAny = null;
         this.krScanC(this,param1);
         if(this.krCandAny == null)
         {
            this.krLog("noc " + param1);
            return;
         }
         var _io:flash.display.InteractiveObject = this.krCandAny as flash.display.InteractiveObject;
         if(_io == null)
         {
            this.krLog("noc-io " + param1);
            return;
         }
         if(param2)
         {
            _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.ROLL_OVER,true,true,1,1,_io));
         }
         else
         {
            _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_DOWN,true,true,1,1,_io));
            _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_UP,true,true,1,1,_io));
            _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.CLICK,true,true,1,1,_io));
         }
         this.krLog("pressc " + param1 + " hover=" + param2 + " -> " + getQualifiedClassName(this.krCandAny));
      }

      private function krStageMove(param1:Number, param2:Number) : void
      {
         this.stage.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_MOVE,true,true,param1,param2));
      }

      private function krStageClick(param1:Number, param2:Number) : void
      {
         this.krStageMove(param1,param2);
         this.stage.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_DOWN,true,true,param1,param2));
         this.stage.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_UP,true,true,param1,param2));
         this.krLog("stclick " + param1 + "," + param2);
      }

      private function krLevel(param1:int, param2:int) : void
      {
         try
         {
            var _g:Object = this.getChildAt(0);
            if(_g == null || _g["startLevel"] == null)
            {
               this.loadGame("save_1");
               _g = this.getChildAt(0);
            }
            _g["startLevel"](param1,param2);
            this.krLog("level " + param1 + " diff " + param2 + " ok");
         }
         catch(err:Error)
         {
            this.krLog("level error " + err.errorID + " " + err.message + " @ " + err.getStackTrace());
         }
      }

      private function krSendNote(param1:String) : void
      {
         try
         {
            var _lv:Level = this.getChildAt(0).getChildAt(0) as Level;
            var _n:Notification = null;
            if(param1 == "NotificationPowerReinforcement") _n = new NotificationPowerReinforcement(_lv, true);
            else if(param1 == "NotificationPowerFireball") _n = new NotificationPowerFireball(_lv, true);
            else if(param1 == "NotificationTipChallenges") _n = new NotificationTipChallenges(_lv, true);
            else if(param1 == "NotificationTipArmor") _n = new NotificationTipArmor(_lv, true);
            else if(param1 == "NotificationTipRallyPoint") _n = new NotificationTipRallyPoint(_lv, true);
            if(_n == null)
            {
               this.krLog("sendnote unsupported " + param1);
               return;
            }
            _lv.pause(true);
            _lv.gui.addChild(_n);
            this.krLog("sendnote ok " + param1);
         }
         catch(e:Error)
         {
            this.krLog("sendnote err " + e.errorID);
         }
      }

      private var krNameCand:flash.display.DisplayObject = null;

      private function krScanName(param1:flash.display.DisplayObjectContainer, param2:String) : void
      {
         if(this.krNameCand != null)
         {
            return;
         }
         var _i:int = 0;
         while(_i < param1.numChildren)
         {
            var _d:flash.display.DisplayObject = param1.getChildAt(_i);
            _i++;
            if(_d.name == param2)
            {
               this.krNameCand = _d;
               return;
            }
            if(_d is flash.display.DisplayObjectContainer)
            {
               this.krScanName(flash.display.DisplayObjectContainer(_d),param2);
               if(this.krNameCand != null)
               {
                  return;
               }
            }
         }
      }

      private function krEvName(param1:String, param2:String) : void
      {
         this.krNameCand = null;
         this.krScanName(this,param2);
         if(this.krNameCand == null)
         {
            this.krLog("evn notfound " + param2);
            return;
         }
         var _io:flash.display.InteractiveObject = this.krNameCand as flash.display.InteractiveObject;
         if(_io == null)
         {
            this.krLog("evn not-io " + param2);
            return;
         }
         var _evConst:Object = flash.events.MouseEvent[param1];
         var _evType:String = (_evConst != null) ? String(_evConst) : param1;
         _io.dispatchEvent(new flash.events.MouseEvent(_evType,true,true,1,1,_io));
         this.krLog("evn " + _evType + " ok " + param2);
      }

      private function krMakePowerSign(param1:Number, param2:Number) : void
      {
         try
         {
            var _lv:Level1 = this.getChildAt(0).getChildAt(0) as Level1;
            if(_lv == null)
            {
               this.krLog("mkpowersign no level1");
               return;
            }
            var _sg:SignNewPower = new SignNewPower(new flash.geom.Point(param1,param2), _lv);
            _lv.powerSign = _sg;
            _lv.decals.addChild(_sg);
            this.krLog("mkpowersign ok " + param1 + "," + param2);
         }
         catch(e:Error)
         {
            this.krLog("mkpowersign err " + e.errorID + " " + e.message);
         }
      }

      private function krEvPath(param1:String, param2:String) : void
      {
         try
         {
            var _a:Array = param2.split(".");
            var _c:flash.display.DisplayObjectContainer = this;
            var _d:flash.display.DisplayObject = null;
            var _i:int = 0;
            while(_i < _a.length)
            {
               _d = _c.getChildAt(int(_a[_i]));
               if(_d == null)
               {
                  this.krLog("evp badpath " + param2 + " at " + _i);
                  return;
               }
               _i++;
               if(_i < _a.length && _d is flash.display.DisplayObjectContainer)
               {
                  _c = flash.display.DisplayObjectContainer(_d);
               }
            }
            var _io:flash.display.InteractiveObject = _d as flash.display.InteractiveObject;
            if(_io == null)
            {
               this.krLog("evp not-io " + param2);
               return;
            }
            var _evConst:Object = flash.events.MouseEvent[param1];
            var _evType:String = (_evConst != null) ? String(_evConst) : param1;
            _io.dispatchEvent(new flash.events.MouseEvent(_evType,true,true,1,1,_io));
            this.krLog("evp " + param1 + " ok " + param2 + " " + _d.name);
         }
         catch(e:Error)
         {
            this.krLog("evp err " + e.errorID + " " + param2);
         }
      }

      private function krPressPath(param1:String) : void
      {
         var _a:Array = param1.split(".");
         var _c:flash.display.DisplayObjectContainer = this;
         var _d:flash.display.DisplayObject = null;
         var _i:int = 0;
         while(_i < _a.length)
         {
            _d = _c.getChildAt(int(_a[_i]));
            if(_d == null)
            {
               this.krLog("badpath " + param1 + " at " + _i);
               return;
            }
            _i++;
            if(_d is flash.display.DisplayObjectContainer)
            {
               _c = flash.display.DisplayObjectContainer(_d);
            }
         }
         if(_d == null || !(_d is flash.display.InteractiveObject))
         {
            this.krLog("notpress " + param1);
            return;
         }
         var _io:flash.display.InteractiveObject = flash.display.InteractiveObject(_d);
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_DOWN,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_UP,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.CLICK,true,true,1,1,_io));
         this.krLog("pressi " + param1 + " ok " + _d.name);
      }

      private function krDecode(param1:String) : String
      {
         var _o:String = "";
         var _i:int = 0;
         while(_i < param1.length)
         {
            if(param1.charAt(_i) == "%" && _i + 2 < param1.length)
            {
               _o += String.fromCharCode(parseInt(param1.substr(_i + 1,2),16));
               _i += 3;
            }
            else
            {
               _o += param1.charAt(_i);
               _i++;
            }
         }
         return _o;
      }

      private function krPress(param1:String) : void
      {
         param1 = this.krDecode(param1);
         var _d:flash.display.DisplayObject = this.krFind(this,param1);
         if(_d == null)
         {
            this.krLog("nofind " + param1);
            return;
         }
         var _io:flash.display.InteractiveObject = _d as flash.display.InteractiveObject;
         if(_io == null)
         {
            this.krLog("not in teractive " + param1);
            return;
         }
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_DOWN,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_UP,true,true,1,1,_io));
         _io.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.CLICK,true,true,1,1,_io));
         this.krLog("press " + param1 + " ok");
      }

      private function krMove(param1:Number, param2:Number) : void
      {
         var _t:flash.display.InteractiveObject = this.krTarget(param1,param2);
         var _lp:flash.geom.Point = _t.globalToLocal(new flash.geom.Point(param1,param2));
         _t.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_MOVE,true,true,_lp.x,_lp.y,_t));
      }

      private function krClick(param1:Number, param2:Number) : void
      {
         var _t:flash.display.InteractiveObject = this.krTarget(param1,param2);
         var _lp:flash.geom.Point = _t.globalToLocal(new flash.geom.Point(param1,param2));
         this.krLog("hit " + _t.name + " p=" + (_t.parent ? _t.parent.name : "null") + " xy=" + int(_lp.x) + "," + int(_lp.y));
         _t.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_DOWN,true,true,_lp.x,_lp.y,_t));
         _t.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.MOUSE_UP,true,true,_lp.x,_lp.y,_t));
         _t.dispatchEvent(new flash.events.MouseEvent(flash.events.MouseEvent.CLICK,true,true,_lp.x,_lp.y,_t));
      }

      private function krShot(param1:String) : void
      {
         try
         {
            if(this.krBD == null)
            {
               this.krBD = new flash.display.BitmapData(700,600,false,0xFF000000);
            }
            var _r:flash.geom.Rectangle = new flash.geom.Rectangle(0,0,700,600);
            this.krLog("s1 bd ok");
            this.krBD.fillRect(_r,4278190080);
            this.krBD.draw(this);
            this.krLog("s2 draw ok");
            var _px:flash.utils.ByteArray = this.krBD.getPixels(_r);
            _px.position = 0;
            this.krLog("s3 pixels " + _px.length);
            var _body:flash.utils.ByteArray = new flash.utils.ByteArray();
            var _n:int = 700 * 600;
            var _last:int = 0;
            var _cnt:int = 0;
            var _pairs:int = 0;
            var _i:int = 0;
            var _c:int = 0;
            while(_i < _n)
            {
               _c = _px.readUnsignedInt();
               if(_i == 0)
               {
                  _last = _c;
                  _cnt = 1;
               }
               else if(_c == _last && _cnt < 1048575)
               {
                  _cnt++;
               }
               else
               {
                  _body.writeUnsignedInt(_cnt);
                  _body.writeUnsignedInt(_last);
                  _pairs++;
                  _last = _c;
                  _cnt = 1;
               }
               _i++;
            }
            _body.writeUnsignedInt(_cnt);
            _body.writeUnsignedInt(_last);
            _pairs++;
            var _hdr:flash.utils.ByteArray = new flash.utils.ByteArray();
            _hdr.writeShort(700);
            _hdr.writeShort(600);
            _hdr.writeInt(this.krFrame);
            _hdr.writeUnsignedInt(_pairs);
            _hdr.writeBytes(_body);
            var _req:flash.net.URLRequest = new flash.net.URLRequest("http://127.0.0.1:8712/shot/" + param1);
            _req.method = flash.net.URLRequestMethod.POST;
            _req.contentType = "application/octet-stream";
            _req.data = _hdr;
            var _u:flash.net.URLLoader = new flash.net.URLLoader();
            _u.load(_req);
         }
         catch(err:Error)
         {
            this.krLog("shot error " + err.errorID + " " + err.message);
         }
      }

