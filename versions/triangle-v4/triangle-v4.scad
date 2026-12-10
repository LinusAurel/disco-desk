// STM32F746G-DISCO MB1191B, millimetres. Positive Y points toward CN14.
part = "plate"; // [plate, shell, carrier, assembled]
profile = "balanced"; // [low, balanced, symmetric]
tilt = profile == "low" ? 35 : profile == "balanced" ? 40 : 46;
mount_pitch = [122,72];
window_size = [99,57.8];
window_y = -2;
usb_x = 44.37;
$fn = 64;

width = 136.8;
port_face = 41.45;
usb_z = -3.55;
clip_shift = (144-width)/2;
rear_draft = profile == "symmetric" ? 1/tan(tilt) : 0.51;
origin_height = profile == "low" ? 39 : 40;
// Use the V3 socket axis as the reference for the rear surface.
usb_wall_y = (74.5-0.51*43+usb_z*(sin(35)-0.51*cos(35)))
    / (cos(35)+0.51*sin(35));
rear_y = world_y(usb_wall_y,usb_z)
    + rear_draft*(origin_height+usb_wall_y*sin(tilt)+usb_z*cos(tilt))
    + (profile == "balanced" ? 3 : 0);
face = 10.1;
glass_clearance_plane = 8.15;
split_z = 3.4;
wall = 2.5;
carrier_inset = 2.45;
socket_reinforcement = 2.2;
rear_vent_shift = max(0,rear_y-74.5);
radius = 4;
clip_y = [-9,15];

module board_frame() {
    translate([0,0,origin_height]) rotate([tilt,0,0]) children();
}

module rounded_slice(w,d,r,h=0.1) {
    linear_extrude(h) offset(r=r) square([w-2*r,d-2*r],center=true);
}

module along_x(w) {
    multmatrix([[0,0,1,0],[1,0,0,0],[0,1,0,0],[0,0,0,1]])
        linear_extrude(w,center=true) children();
}

// Offset each plane by the radius before rounding, keeping the design faces tangent.
module wedge(inset, fillet, bottom, face_z) {
    rear = rear_y-(inset+fillet)*sqrt(1+rear_draft*rear_draft);
    low = bottom+fillet;
    intercept = origin_height+(face_z-fillet)/cos(tilt);
    rear_top_z = (intercept+tan(tilt)*rear)/(1+rear_draft*tan(tilt));
    nose = (low-intercept)/tan(tilt);
    minkowski() {
        along_x(width-2*(inset+fillet)) polygon([
            [nose,low],[rear-rear_draft*low,low],[rear-rear_draft*rear_top_z,rear_top_z]]);
        sphere(r=fillet,$fn=48);
    }
}

module port_pad(start, size, end_size, length) {
    board_frame() translate([usb_x,start,usb_z]) rotate([-90,0,0])
        linear_extrude(length,scale=[end_size[0]/size[0],end_size[1]/size[1]])
            offset(r=2) square([size[0]-4,size[1]-4],center=true);
}

module openings() {
    board_frame() hull()
        for (v=[[glass_clearance_plane-0.4,0],[face+0.3,3.2]])
            translate([0,window_y,v[0]])
                rounded_slice(window_size[0]+v[1],window_size[1]+v[1],1+v[1]/2);
    board_frame() {
        // Internal lead-in clears CN14 as the shell descends vertically.
        translate([usb_x-5.12,37,-9.6]) cube([10.24,4.02,7.13]);
        // Only the metal nose passes through this aperture.
        translate([usb_x,75,usb_z]) rotate([90,0,0])
            rounded_slice(9.8,5.8,0.75,43);
    }
    // A solid recess floor supports the small socket opening.
    port_pad(port_face,[13.6,10.2],[15.4,12.0],10);

}

module shell() {
    difference() {
        intersection() {
            wedge(0,radius,-1.45,face+0.14);
            translate([-100,-100,0.22]) cube([200,200,130]);
            board_frame() translate([-115,-140,face-150]) cube([230,280,150]);
        }
        difference() {
            intersection() {
                wedge(wall,1.5,-16,glass_clearance_plane);
                // Keep the nose solid down to the mating face.
                translate([-100,-64,split_z]) cube([200,180,160]);
            }
            // Retain a continuous skin behind the shallow exterior pad.
            port_pad(port_face-socket_reinforcement,[18,14.6],[20,16.6],11);
        }
        translate([0,0,-0.5]) linear_extrude(split_z+0.5)
            offset(delta=-1.65) footprint();
        hull() {
            translate([0,0,-0.10]) linear_extrude(0.10)
                offset(delta=-1.15) footprint();
            translate([0,0,1.15]) linear_extrude(0.10)
                offset(delta=-1.65) footprint();
        }
        for (x=[-36,-24,24,36],s=[-1,1])
            translate([x-1.6,s>0 ? 49+rear_vent_shift : -79,-0.1]) cube([3.2,32,1.1]);
        for (s=[-1,1],y=clip_y) scale([s,1,1])
            translate([65.35,y-4.4,-0.1]) cube([1.3,8.8,4.35]);
        openings();
        for (side=[-1,1],y=clip_y)
            scale([side,1,1]) translate([69.15-clip_shift,y-4.25,14.4]) cube([1.62,8.5,4.2]);
    }
    // Stops touch the PCB edge only if lifted; the flex cable stays clear.
    board_frame() for (side=[-1,1],y=[-28.3,28.3])
        translate([side*62-1.6,y-1.35,1.05]) cube([3.2,2.7,7.4]);
}

// Use the very same exterior section for the skirt and its recessed floor.
module footprint() {
    projection(cut=true) translate([0,0,-0.22]) wedge(0,radius,-1.45,face+0.14);
}
module carrier_plate() {
    union() {
        hull() {
            linear_extrude(0.08) offset(delta=-carrier_inset-0.35) footprint();
            translate([0,0,0.55]) linear_extrude(0.08)
                offset(delta=-carrier_inset) footprint();
        }
        translate([0,0,0.55]) linear_extrude(split_z-0.55)
            offset(delta=-carrier_inset) footprint();
    }
}
function world_y(y,z) = y*cos(tilt)-z*sin(tilt);
module pad(x,y,z,r,h=0.2) {
    board_frame() translate([x,y,z]) cylinder(h=h,r=r);
}

module seat(x,y) {
    difference() {
        translate([x,0,0]) {
            // Ruled transition from a level base to a tilted annular seat.
            n=64;
            pts=[for (k=[0:2],i=[0:n-1]) let(a=360*i/n,
                r=k==0 ? 5.8 : 5.6, v=y+r*sin(a), h=k==1 ? -19.5 : -1.6)
                [r*cos(a),k==0 ? world_y(y,-18.5)+r*sin(a) : world_y(v,h),
                 k==0 ? 2.9 : origin_height+v*sin(tilt)+h*cos(tilt)]];
            polyhedron(pts,concat([[for(i=[0:n-1]) i]],
                [for(k=[0:1],i=[0:n-1]) each
                    [[k*n+i,(k+1)*n+i,(k+1)*n+(i+1)%n],
                     [k*n+i,(k+1)*n+(i+1)%n,k*n+(i+1)%n]]],
                [[for(i=[n-1:-1:0]) 2*n+i]]));
        }
        pad(x,y,-19.1,4.55,19);
    }
}

// Locate the board on its cut edges independently of spacer diameter.
module edge_guide(x,side) {
    board_frame() translate([x,0,0]) scale([1,side,1]) difference() {
        union() {
            translate([-1.9,39.1,-4.2]) cube([3.8,2.73,2.45]);
            translate([-1.9,40.28,-3.3]) cube([3.8,1.55,4.1]);
        }
        translate([0,36,-20]) cylinder(h=19,r=4.55);
    }
}

module spring_clip() {
    rotate([90,0,0]) linear_extrude(8,center=true)
        offset(r=0.23) offset(delta=-0.23)
            polygon([[66.8,2.7],[69.1,2.7],[69.1,4],[68.98,5.1],
                     [68.98,14.65],[70.03,15.2],[70.03,15.85],
                     [68.65,18.3],[67.55,18.3],[67.55,5.2],
                     [67.35,4.3],[66.8,3.8]]);
}

module carrier_body() {
    union() {
        difference() {
            carrier_plate();
            // Narrow underside air channels reach the open perimeter on a flat desk.
            for (x=[-36,-24,24,36],s=[-1,1]) {
                translate([x-1.6,s>0 ? 49+rear_vent_shift : -79,-0.1]) cube([3.2,32,1.1]);
                translate([x-1.6,s>0 ? 49+rear_vent_shift : -55,-0.1]) cube([3.2,6,3.8]);
            }
            // Straight shim access between each latch and side wall, from below.
            for (s=[-1,1],y=clip_y)
                scale([s,1,1]) translate([65.55,y-4.4,-0.1]) cube([1.15,8.8,3.7]);
        }
        intersection() {
            translate([0,0,45]) cube([width-2*(wall+0.38),150,90],center=true);
            union() for (x=[-mount_pitch[0]/2,mount_pitch[0]/2],y=[-mount_pitch[1]/2,mount_pitch[1]/2])
                seat(x,y);
        }
        for (x=[-61,61],s=[-1,1]) edge_guide(x,s);
        for (s=[-1,1],y=clip_y) scale([s,1,1]) translate([-clip_shift,y,0]) spring_clip();
    }
}

module carrier() {
    difference() {
        carrier_body();
        // Keep the CN10 housing and its soldered pins clear of the seat.
        board_frame() translate([-56.25,23.4,-7.2]) cube([10.1,18.3,7]);
    }
}

module face_down() {
    translate([0,0,face]) rotate([180-tilt,0,0]) translate([0,0,-origin_height]) shell();
}
if (part=="shell-installed") shell();
else if (part=="overlap") intersection() { shell(); carrier(); }
else if (part=="assembled") { shell(); carrier(); }
else if (part=="carrier") carrier();
else if (part=="shell") face_down();
else { render() carrier(); translate([0,147,0]) render() face_down(); }
