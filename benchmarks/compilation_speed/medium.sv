// Benchmark: Medium complexity compilation
// Tests parser performance with multiple functions and types

struct Point {
    x: float,
    y: float
}

impl Point {
    function new(x: float, y: float) -> Point {
        Point { x, y }
    }
    
    function distance(&self, other: &Point) -> float {
        let dx = self.x - other.x
        let dy = self.y - other.y
        math::sqrt(dx * dx + dy * dy)
    }
    
    function add(&self, other: &Point) -> Point {
        Point::new(self.x + other.x, self.y + other.y)
    }
}

struct Rectangle {
    top_left: Point,
    bottom_right: Point
}

impl Rectangle {
    function new(x1: float, y1: float, x2: float, y2: float) -> Rectangle {
        Rectangle {
            top_left: Point::new(x1, y1),
            bottom_right: Point::new(x2, y2)
        }
    }
    
    function area(&self) -> float {
        let width = self.bottom_right.x - self.top_left.x
        let height = self.top_left.y - self.bottom_right.y
        width * height
    }
    
    function contains(&self, point: &Point) -> bool {
        point.x >= self.top_left.x &&
        point.x <= self.bottom_right.x &&
        point.y <= self.top_left.y &&
        point.y >= self.bottom_right.y
    }
}

function calculate_distance(p1: Point, p2: Point) -> float {
    p1.distance(&p2)
}

function main() -> int {
    let p1 = Point::new(0.0, 0.0)
    let p2 = Point::new(3.0, 4.0)
    
    let distance = calculate_distance(p1, p2)
    println("Distance: " + distance.to_string())
    
    let rect = Rectangle::new(0.0, 10.0, 10.0, 0.0)
    let area = rect.area()
    println("Area: " + area.to_string())
    
    let test_point = Point::new(5.0, 5.0)
    if rect.contains(&test_point) {
        println("Point is inside rectangle")
    }
    
    return 0
}
