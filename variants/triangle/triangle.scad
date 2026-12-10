// STM32F746G-DISCO MB1191B, millimetres. Positive Y points toward CN14.
part = "plate"; // [plate, shell, carrier, assembled]
engraved = false; // [false, true]
tilt = 35;
mount_pitch = [122,72];
window_size = [99,57.8];
window_y = -2;
usb_x = 44.5;
$fn = 64;

width = 136.8;
port_face = 42.25;
usb_z = -3.7;
clip_shift = (144-width)/2;
rear_y = 74.5;
rear_draft = 0.51;
origin_height = 43;
face = 10.1;
glass_clearance_plane = 7.8;
split_z = 3.4;
wall = 2.5;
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
            [nose,low],[rear-rear_draft*low,low],
            [rear-rear_draft*rear_top_z,rear_top_z]]);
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
        for (v=[[glass_clearance_plane-0.4,0],[face+0.3,2.4]])
            translate([0,window_y,v[0]])
                rounded_slice(window_size[0]+v[1],window_size[1]+v[1],1+v[1]/2);
    board_frame() {
        // Only the metal nose passes through this aperture.
        translate([usb_x,75,usb_z]) rotate([90,0,0])
            rounded_slice(9.8,5.8,0.75,43);
    }
    // A solid recess floor supports the small socket opening.
    port_pad(port_face,[17,11],[28,22],10);

}

module shell() {
    difference() {
        intersection() {
            wedge(0,radius,1.35,face+0.14);
            translate([-100,-100,split_z]) cube([200,200,130]);
            board_frame() translate([-115,-140,face-150]) cube([230,280,150]);
        }
        difference() {
            wedge(wall,1.5,-16,glass_clearance_plane);
            // Retain a continuous skin behind the shallow exterior pad.
            port_pad(port_face-1,[19,13],[30,24],10);
        }
        openings();
        if (engraved) board_frame() translate([0,-51.5,face-0.55])
            linear_extrude(0.8) text("Disco-Desk",size=4.2,font="Arial:style=Regular",
                halign="center",valign="center",spacing=1.08);
        for (side=[-1,1],y=clip_y)
            scale([side,1,1]) translate([69.15-clip_shift,y-6,13]) cube([1.62,12,4]);
    }
    // Stops touch the PCB edge only if lifted; the flex cable stays clear.
    board_frame() for (side=[-1,1],y=[-28.3,28.3])
        translate([side*62-1.6,y-1.35,0.3]) cube([3.2,2.7,7.85]);
}

module carrier_plate() {
    rear_edge = rear_y - rear_draft*split_z - 0.55;
    nose_center_z = 1.35+radius;
    nose_center_y = (nose_center_z-origin_height-(face+0.14-radius)/cos(tilt))/tan(tilt);
    front_edge = nose_center_y-sqrt(radius*radius-pow(split_z-nose_center_z,2))+0.55;
    mid = (rear_edge+front_edge)/2;
    depth = rear_edge-front_edge;
    hull() {
        translate([0,mid,0]) rounded_slice(width-3,depth-1.5,4);
        translate([0,mid,1.2]) rounded_slice(width-1,depth,4);
        translate([0,mid,split_z-0.1]) rounded_slice(width-1,depth,4);
    }
}

function world_y(y,z) = y*cos(tilt)-z*sin(tilt);
module pad(x,y,z,r,h=0.2) {
    board_frame() translate([x,y,z]) cylinder(h=h,r=r);
}

module seat(x,y) {
    difference() {
        hull() {
            translate([x,world_y(y,-18.5),2.9]) cylinder(h=0.3,r=5.8);
            pad(x,y,-19.5,5.6);
            pad(x,y,-1.8,5.6);
        }
        pad(x,y,-19.1,4.55,19);
    }
}

module spring_clip() {
    rotate([90,0,0]) linear_extrude(8,center=true)
        polygon([[67.3,3],[69.05,3],[69.05,13.2],[70.05,13.65],
                 [70.05,14.4],[68.9,16.75],[67.3,16.75]]);
}

module carrier() {
    union() {
        carrier_plate();
        intersection() {
            translate([0,0,45]) cube([width-2*(wall+0.38),150,90],center=true);
            union() for (x=[-mount_pitch[0]/2,mount_pitch[0]/2],y=[-mount_pitch[1]/2,mount_pitch[1]/2])
                seat(x,y);
        }
        for (s=[-1,1],y=clip_y) scale([s,1,1]) translate([-clip_shift,y,0]) spring_clip();
    }
}

module face_down() {
    translate([0,0,face]) rotate([180-tilt,0,0]) translate([0,0,-origin_height]) shell();
}
if (part=="assembled") { shell(); carrier(); }
else if (part=="carrier") carrier();
else if (part=="shell") face_down();
else { render() carrier(); translate([0,147,0]) render() face_down(); }
