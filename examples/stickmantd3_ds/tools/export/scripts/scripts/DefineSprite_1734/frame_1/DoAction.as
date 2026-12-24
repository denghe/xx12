sizeX = this._width / 2;
sizeY = this._height / 2;
ts = 100;
scalespeed = 0;
scale = 100;
speed = 0.7;
decel = 0.3;
down = 0;
this.onMouseDown = function()
{
   down = 1;
};
this.onMouseUp = function()
{
   down = 0;
};
out = 0;
