- **A mod can draw a route on the map like a mission's, with its distance.** `mapRouteAdd` goes to a place,
  `mapRouteAddForEntity` to an entity and `mapRouteAddForMarker` to a map marker. In Lua it is `vh.route_add`. There is one route
  at a time over all mods, and the player's waypoint is left alone. The HUD shows the distance while there is no waypoint and no
  mission route. Seen in the game on larp from a car.
  We have not seen the line on foot yet.
