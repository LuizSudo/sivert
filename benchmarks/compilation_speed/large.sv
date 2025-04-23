// Benchmark: Large file compilation
// Tests compiler performance on large codebases with generics and traits

import core::*
import collections::*

trait Drawable {
    function draw(&self) -> string
}

trait Movable {
    function move(&mut self, dx: float, dy: float) -> void
}

struct Vector2D {
    x: float,
    y: float
}

impl Vector2D {
    function new(x: float, y: float) -> Vector2D {
        Vector2D { x, y }
    }
    
    function length(&self) -> float {
        math::sqrt(self.x * self.x + self.y * self.y)
    }
    
    function normalize(&self) -> Vector2D {
        let len = self.length()
        Vector2D::new(self.x / len, self.y / len)
    }
    
    function dot(&self, other: &Vector2D) -> float {
        self.x * other.x + self.y * other.y
    }
}

struct Circle {
    center: Vector2D,
    radius: float,
    color: string
}

impl Circle {
    function new(x: float, y: float, r: float) -> Circle {
        Circle {
            center: Vector2D::new(x, y),
            radius: r,
            color: "red"
        }
    }
    
    function area(&self) -> float {
        math::PI * self.radius * self.radius
    }
    
    function contains(&self, point: &Vector2D) -> bool {
        let dx = point.x - self.center.x
        let dy = point.y - self.center.y
        dx * dx + dy * dy <= self.radius * self.radius
    }
}

impl Drawable for Circle {
    function draw(&self) -> string {
        "Circle at (" + self.center.x.to_string() + 
        "," + self.center.y.to_string() + 
        ") radius=" + self.radius.to_string()
    }
}

impl Movable for Circle {
    function move(&mut self, dx: float, dy: float) -> void {
        self.center.x += dx
        self.center.y += dy
    }
}

struct Rectangle {
    position: Vector2D,
    width: float,
    height: float,
    color: string
}

impl Rectangle {
    function new(x: float, y: float, w: float, h: float) -> Rectangle {
        Rectangle {
            position: Vector2D::new(x, y),
            width: w,
            height: h,
            color: "blue"
        }
    }
    
    function area(&self) -> float {
        self.width * self.height
    }
    
    function perimeter(&self) -> float {
        2.0 * (self.width + self.height)
    }
}

impl Drawable for Rectangle {
    function draw(&self) -> string {
        "Rectangle at (" + self.position.x.to_string() + 
        "," + self.position.y.to_string() + 
        ") " + self.width.to_string() + "x" + self.height.to_string()
    }
}

impl Movable for Rectangle {
    function move(&mut self, dx: float, dy: float) -> void {
        self.position.x += dx
        self.position.y += dy
    }
}

enum Shape {
    Circle(Circle),
    Rectangle(Rectangle),
    Triangle(Vector2D, Vector2D, Vector2D)
}

impl Shape {
    function area(&self) -> float {
        match self {
            Shape::Circle(c) => c.area(),
            Shape::Rectangle(r) => r.area(),
            Shape::Triangle(p1, p2, p3) => {
                // Heron's formula
                let a = Vector2D::new(p2.x - p1.x, p2.y - p1.y).length()
                let b = Vector2D::new(p3.x - p2.x, p3.y - p2.y).length()
                let c = Vector2D::new(p1.x - p3.x, p1.y - p3.y).length()
                let s = (a + b + c) / 2.0
                math::sqrt(s * (s - a) * (s - b) * (s - c))
            }
        }
    }
}

struct Canvas {
    shapes: Vec<Shape>,
    width: int,
    height: int
}

impl Canvas {
    function new(width: int, height: int) -> Canvas {
        Canvas {
            shapes: Vec::new(),
            width,
            height
        }
    }
    
    function add_shape(&mut self, shape: Shape) -> void {
        self.shapes.push(shape)
    }
    
    function total_area(&self) -> float {
        let mut total = 0.0
        for shape in &self.shapes {
            total += shape.area()
        }
        total
    }
    
    function render(&self) -> string {
        let mut result = "Canvas " + self.width.to_string() + 
                        "x" + self.height.to_string() + "\n"
        
        for shape in &self.shapes {
            result += "  - Area: " + shape.area().to_string() + "\n"
        }
        
        result += "Total area: " + self.total_area().to_string()
        result
    }
}

function process_shapes<T>(items: Vec<T>) -> int where T: Drawable {
    let mut count = 0
    for item in items {
        println(item.draw())
        count += 1
    }
    count
}

function calculate_statistics(values: &[float]) -> (float, float, float) {
    if values.is_empty() {
        return (0.0, 0.0, 0.0)
    }
    
    let mut sum = 0.0
    let mut min_val = values[0]
    let mut max_val = values[0]
    
    for val in values {
        sum += val
        if val < min_val { min_val = val }
        if val > max_val { max_val = val }
    }
    
    let mean = sum / (values.len() as float)
    (mean, min_val, max_val)
}

function main() -> int {
    let mut canvas = Canvas::new(800, 600)
    
    // Create shapes
    let circle1 = Circle::new(100.0, 100.0, 50.0)
    let circle2 = Circle::new(300.0, 200.0, 75.0)
    let rect1 = Rectangle::new(150.0, 150.0, 200.0, 100.0)
    let rect2 = Rectangle::new(400.0, 300.0, 150.0, 150.0)
    
    canvas.add_shape(Shape::Circle(circle1))
    canvas.add_shape(Shape::Circle(circle2))
    canvas.add_shape(Shape::Rectangle(rect1))
    canvas.add_shape(Shape::Rectangle(rect2))
    
    // Render canvas
    println(canvas.render())
    
    // Test movable objects
    let mut movable_circle = Circle::new(0.0, 0.0, 10.0)
    movable_circle.move(5.0, 5.0)
    println(movable_circle.draw())
    
    // Statistics
    let areas = vec![
        circle1.area(),
        circle2.area(),
        rect1.area(),
        rect2.area()
    ]
    
    let (mean, min_area, max_area) = calculate_statistics(&areas)
    println("Mean area: " + mean.to_string())
    println("Min area: " + min_area.to_string())
    println("Max area: " + max_area.to_string())
    
    return 0
}
